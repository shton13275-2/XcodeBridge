"""Create a reproducible, read-only Mach-O vs LLVM inspection bundle.

This tool does not claim semantic parity. It captures both tools' outputs so a
reviewer can compare the same input file and record discrepancies.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

from xcodebridge.macho import MachOParseError, parse_file


LLVM_OPTIONS = [
    "--file-header",
    "--sections",
    "--symbols",
    "--macho-segment",
    "--macho-version-min",
    "--macho-target-triple",
]


def _run(command: list[str], timeout: int) -> dict[str, Any]:
    try:
        result = subprocess.run(
            command,
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
        )
    except subprocess.TimeoutExpired as exc:
        return {
            "command": command,
            "returncode": None,
            "stdout": exc.stdout or "",
            "stderr": exc.stderr or "",
            "error": f"command timed out after {timeout} seconds",
        }
    except OSError as exc:
        return {
            "command": command,
            "returncode": None,
            "stdout": "",
            "stderr": "",
            "error": str(exc),
        }
    return {
        "command": command,
        "returncode": result.returncode,
        "stdout": result.stdout,
        "stderr": result.stderr,
    }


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
            "metadata": parse_file(binary).__dict__,
        }
        # Dataclasses contain nested dataclasses; convert through the same
        # serializer used by the parser CLI.
        from dataclasses import asdict
        parser_result["metadata"] = asdict(parse_file(binary))
    except (OSError, MachOParseError) as exc:
        parser_result = {"status": "error", "error": str(exc)}

    executable = shutil.which(llvm_readobj)
    if executable is None and Path(llvm_readobj).is_file():
        executable = str(Path(llvm_readobj).resolve())

    if executable is None:
        version_result = {
            "command": [llvm_readobj, "--version"],
            "returncode": None,
            "stdout": "",
            "stderr": "",
            "error": "llvm-readobj executable was not found on PATH or at the supplied path",
        }
        inspection_result = {
            "command": [llvm_readobj, *LLVM_OPTIONS, str(binary)],
            "returncode": None,
            "stdout": "",
            "stderr": "",
            "error": "llvm-readobj executable was not found on PATH or at the supplied path",
        }
    else:
        version_result = _run([executable, "--version"], timeout)
        inspection_result = _run([executable, *LLVM_OPTIONS, str(binary)], timeout)

    return {
        "schema_version": 1,
        "comparison_status": "manual-review-required",
        "input": {
            "path": str(binary),
            "size_bytes": binary.stat().st_size,
            "sha256": digest.hexdigest(),
        },
        "xcodebridge_parser": parser_result,
        "llvm_readobj": {
            "version": version_result,
            "inspection": inspection_result,
        },
        "review_checklist": [
            "Compare CPU type/subtype and file type.",
            "Compare segment names, VM ranges, and file ranges.",
            "Compare section names, addresses, sizes, and file offsets.",
            "Compare symbol names, types, section indexes, and values.",
            "Record every mismatch and whether it is an unsupported field or a parser defect.",
            "Do not mark parity as established from tool exit codes alone.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Capture XcodeBridge and LLVM Mach-O inspection results for one file."
    )
    parser.add_argument("binary", type=Path, help="Mach-O or FAT Mach-O input file")
    parser.add_argument(
        "--llvm-readobj",
        default="llvm-readobj",
        help="llvm-readobj executable name or full path (default: llvm-readobj)",
    )
    parser.add_argument("--timeout", type=int, default=120, help="per-command timeout in seconds")
    parser.add_argument("--output", type=Path, help="write JSON report to this path instead of stdout")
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

    parser_status = report["xcodebridge_parser"]["status"]
    llvm_status = report["llvm_readobj"]["inspection"].get("returncode")
    if parser_status != "success" or llvm_status != 0:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
