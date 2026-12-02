"""Create a reproducible, read-only Mach-O vs LLVM comparison report."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
from dataclasses import asdict
from pathlib import Path
from typing import Any

from xcodebridge.macho import MachOParseError, parse_file


LLVM_OPTIONS = [
    "--file-header",
    "--sections",
    "--symbols",
    "--macho-segment",
    "--macho-version-min",
]


def _run(command: list[str], timeout: int) -> dict[str, Any]:
    try:
        result = subprocess.run(
            command, check=False, capture_output=True, text=True,
            encoding="utf-8", errors="replace", timeout=timeout,
        )
    except subprocess.TimeoutExpired as exc:
        return {
            "command": command, "returncode": None,
            "stdout": exc.stdout or "", "stderr": exc.stderr or "",
            "error": f"command timed out after {timeout} seconds",
        }
    except OSError as exc:
        return {
            "command": command, "returncode": None,
            "stdout": "", "stderr": "", "error": str(exc),
        }
    return {
        "command": command, "returncode": result.returncode,
        "stdout": result.stdout, "stderr": result.stderr,
    }


def _blocks(text: str, label: str) -> list[str]:
    """Extract balanced brace blocks following occurrences of label."""
    result = []
    search_from = 0
    needle = label + " {"
    while True:
        start = text.find(needle, search_from)
        if start < 0:
            break
        opening = start + len(label) + 1
        depth = 0
        end = None
        for index in range(opening, len(text)):
            if text[index] == "{":
                depth += 1
            elif text[index] == "}":
                depth -= 1
                if depth == 0:
                    end = index + 1
                    break
        if end is None:
            break
        result.append(text[opening:end])
        search_from = end
    return result


def _number(block: str, key: str) -> int | None:
    match = re.search(
        rf"^\s*{re.escape(key)}:\s*(0x[0-9A-Fa-f]+|[0-9]+)\b",
        block, re.MULTILINE,
    )
    return int(match.group(1), 0) if match else None


def _parenthesized_number(block: str, key: str) -> int | None:
    match = re.search(
        rf"^\s*{re.escape(key)}:.*?\((0x[0-9A-Fa-f]+)\)",
        block, re.MULTILINE,
    )
    return int(match.group(1), 16) if match else None


def _version_tuple(value: str) -> list[int]:
    parts = [int(part) for part in value.split(".")]
    return (parts + [0, 0, 0])[:3]


def _named_value(block: str, key: str) -> str | None:
    match = re.search(
        rf"^\s*{re.escape(key)}:\s*(.*?)\s+\([^\n)]*\)\s*$",
        block, re.MULTILINE,
    )
    return match.group(1) if match else None


def _parse_llvm_output(text: str) -> dict[str, Any]:
    header_blocks = _blocks(text, "MachHeader")
    header = header_blocks[0] if header_blocks else ""
    header_values = {}
    for key in ("CpuType", "CpuSubType", "FileType"):
        match = re.search(
            rf"^\s*{key}:.*?\((0x[0-9A-Fa-f]+)\)",
            header, re.MULTILINE,
        )
        header_values[key] = int(match.group(1), 16) if match else None

    section_region = text.split("Sections [", 1)[1].split("Symbols [", 1)[0] if "Sections [" in text and "Symbols [" in text else ""
    symbol_region = text.split("Symbols [", 1)[1] if "Symbols [" in text else ""
    sections = []
    for block in _blocks(section_region, "Section"):
        sections.append({
            "name": _named_value(block, "Name"),
            "segment_name": _named_value(block, "Segment"),
            "address": _number(block, "Address"),
            "size": _number(block, "Size"),
            "file_offset": _number(block, "Offset"),
        })

    symbols = []
    for block in _blocks(symbol_region, "Symbol"):
        symbols.append({
            "name": _named_value(block, "Name"),
            "symbol_type": _parenthesized_number(block, "Type"),
            "external": bool(re.search(r"^\s*Extern\s*$", block, re.MULTILINE)),
            "section_index": _parenthesized_number(block, "Section"),
            "value": _number(block, "Value"),
        })

    segments = []
    for block in _blocks(text, "Segment"):
        segments.append({
            # Use horizontal whitespace only: \\s* can consume the newline after
            # an empty Name field and accidentally capture the following Size line.
            "name": re.search(r"^[ \\t]*Name:[ \\t]*(.*?)[ \\t]*$", block, re.MULTILINE).group(1)
                    if re.search(r"^[ \\t]*Name:[ \\t]*(.*?)[ \\t]*$", block, re.MULTILINE) else None,
            "vm_address": _number(block, "vmaddr"),
            "vm_size": _number(block, "vmsize"),
            "file_offset": _number(block, "fileoff"),
            "file_size": _number(block, "filesize"),
        })

    version_blocks = _blocks(text, "MinVersion")
    version = None
    if version_blocks:
        block = version_blocks[0]
        platform_match = re.search(r"^\s*Platform:\s*(.*?)\s*$", block, re.MULTILINE)
        min_match = re.search(r"^\s*Version:\s*([0-9.]+)", block, re.MULTILINE)
        sdk_match = re.search(r"^\s*SDK:\s*([0-9.]+)", block, re.MULTILINE)
        if platform_match and min_match and sdk_match:
            version = {
                "platform": platform_match.group(1),
                "min_os": min_match.group(1),
                "sdk": sdk_match.group(1),
            }

    return {
        "header": header_values,
        "sections": sections,
        "symbols": symbols,
        "segments": segments,
        "build_version": version,
    }


def _packed_version(value: int) -> str:
    return f"{(value >> 16) & 0xffff}.{(value >> 8) & 0xff}.{value & 0xff}"


def _field_result(parser_value: Any, llvm_value: Any) -> dict[str, Any]:
    if parser_value is None or llvm_value is None:
        return {"status": "unsupported", "xcodebridge": parser_value, "llvm": llvm_value}
    return {
        "status": "matched" if parser_value == llvm_value else "mismatch",
        "xcodebridge": parser_value,
        "llvm": llvm_value,
    }


def compare_metadata(metadata: dict[str, Any], llvm_text: str) -> dict[str, Any]:
    """Compare fields that this helper can normalize from llvm-readobj text."""
    if metadata.get("format") != "thin" or len(metadata.get("slices", [])) != 1:
        return {
            "status": "partial",
            "fields": {},
            "note": "Automatic comparison currently supports thin Mach-O files only.",
        }

    image = metadata["slices"][0]["image"]
    llvm = _parse_llvm_output(llvm_text)
    parser_header = {
        "CpuType": image["cpu_type"],
        "CpuSubType": image["cpu_subtype"],
        "FileType": image["file_type"],
    }
    parser_sections = [
        {
            "name": section["name"],
            "segment_name": section["segment_name"],
            "address": section["address"],
            "size": section["size"],
            "file_offset": section["file_offset"],
        }
        for segment in image["segments"] for section in segment["sections"]
    ]
    parser_symbols = [
        {
            "name": symbol["name"],
            "symbol_type": symbol["symbol_type"] & 0x0E,
            "external": bool(symbol["symbol_type"] & 0x01),
            "section_index": symbol["section_index"],
            "value": symbol["value"],
        }
        for symbol in image["symbols"]
    ]
    parser_segments = [
        {
            "name": segment["name"],
            "vm_address": segment["vm_address"],
            "vm_size": segment["vm_size"],
            "file_offset": segment["file_offset"],
            "file_size": segment["file_size"],
        }
        for segment in image["segments"]
    ]

    fields = {
        "header": _field_result(parser_header, llvm["header"]),
        "sections": _field_result(parser_sections, llvm["sections"]),
        "symbols": _field_result(parser_symbols, llvm["symbols"]),
        "segments": _field_result(parser_segments, llvm["segments"]),
    }

    parser_version = image.get("build_version")
    llvm_version = llvm["build_version"]
    if parser_version and llvm_version:
        platform_names = {1: "macos", 2: "ios", 3: "tvos", 4: "watchos"}
        platform = platform_names.get(parser_version["platform"])
        if platform is None:
            fields["build_version"] = _field_result(None, llvm_version)
        else:
            expected_version = {
                "platform": platform,
                "min_os": _version_tuple(_packed_version(parser_version["min_os"])),
                "sdk": _version_tuple(_packed_version(parser_version["sdk"])),
            }
            normalized_llvm_version = {
                "platform": llvm_version["platform"],
                "min_os": _version_tuple(llvm_version["min_os"]),
                "sdk": _version_tuple(llvm_version["sdk"]),
            }
            fields["build_version"] = _field_result(expected_version, normalized_llvm_version)
    else:
        fields["build_version"] = _field_result(parser_version, llvm_version)

    statuses = [value["status"] for value in fields.values()]
    if "mismatch" in statuses:
        status = "mismatch"
    elif "unsupported" in statuses:
        status = "partial"
    else:
        status = "matched"
    return {"status": status, "fields": fields}


def build_report(binary: Path, llvm_readobj: str, timeout: int = 120) -> dict[str, Any]:
    binary = binary.resolve()
    if not binary.is_file():
        raise FileNotFoundError(f"input file does not exist: {binary}")

    digest = hashlib.sha256()
    with binary.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)

    try:
        parser_result: dict[str, Any] = {
            "status": "success",
            "metadata": asdict(parse_file(binary)),
        }
    except (OSError, MachOParseError) as exc:
        parser_result = {"status": "error", "error": str(exc)}

    executable = shutil.which(llvm_readobj)
    if executable is None and Path(llvm_readobj).is_file():
        executable = str(Path(llvm_readobj).resolve())

    if executable is None:
        version_result = {
            "command": [llvm_readobj, "--version"], "returncode": None,
            "stdout": "", "stderr": "",
            "error": "llvm-readobj executable was not found on PATH or at the supplied path",
        }
        inspection_result = {
            "command": [llvm_readobj, *LLVM_OPTIONS, str(binary)], "returncode": None,
            "stdout": "", "stderr": "",
            "error": "llvm-readobj executable was not found on PATH or at the supplied path",
        }
    else:
        version_result = _run([executable, "--version"], timeout)
        inspection_result = _run([executable, *LLVM_OPTIONS, str(binary)], timeout)

    field_comparison = {"status": "not-run", "fields": {}}
    if parser_result["status"] == "success" and inspection_result.get("returncode") == 0:
        field_comparison = compare_metadata(
            parser_result["metadata"], inspection_result.get("stdout", "")
        )

    return {
        "schema_version": 2,
        "comparison_status": field_comparison["status"],
        "field_comparison": field_comparison,
        "input": {
            "path": str(binary),
            "size_bytes": binary.stat().st_size,
            "sha256": digest.hexdigest(),
        },
        "xcodebridge_parser": parser_result,
        "llvm_readobj": {"version": version_result, "inspection": inspection_result},
        "review_checklist": [
            "Review every field marked mismatch or unsupported.",
            "Confirm the same input SHA-256 was inspected by both tools.",
            "Do not treat a partial comparison as full parser parity.",
            "The automated comparison currently handles thin Mach-O metadata only.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Compare XcodeBridge and LLVM metadata for one Mach-O file."
    )
    parser.add_argument("binary", type=Path, help="Mach-O or FAT Mach-O input file")
    parser.add_argument("--llvm-readobj", default="llvm-readobj")
    parser.add_argument("--timeout", type=int, default=120)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.timeout < 1:
        parser.error("--timeout must be at least 1 second")

    try:
        report = build_report(args.binary, args.llvm_readobj, args.timeout)
    except (OSError, ValueError) as exc:
        print(json.dumps({"error": str(exc)}, ensure_ascii=False), file=sys.stderr)
        return 2

    rendered = json.dumps(report, ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(rendered + "\n", encoding="utf-8")
    else:
        print(rendered)

    if report["xcodebridge_parser"]["status"] != "success":
        return 1
    if report["llvm_readobj"]["inspection"].get("returncode") != 0:
        return 1
    return 1 if report["comparison_status"] == "mismatch" else 0


if __name__ == "__main__":
    raise SystemExit(main())
