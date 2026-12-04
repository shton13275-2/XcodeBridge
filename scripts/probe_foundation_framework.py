#!/usr/bin/env python3
"""Observe Apple Foundation header and framework-link availability on a host Clang."""

from __future__ import annotations

import argparse
import json
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path
from typing import Callable

TARGET = "x86_64-apple-macosx13.0"
HEADER_SOURCE = "#import <Foundation/Foundation.h>\nint xcodebridge_foundation_header_probe(void) { return 0; }\n"
LINK_SOURCE = "int xcodebridge_foundation_framework_probe(void) { return 42; }\n"
MACHO_64_LE = bytes.fromhex("cffaedfe")
CPU_TYPE_X86_64 = 0x01000007
MH_DYLIB = 6


def _run(command: list[str], runner: Callable, timeout: int) -> dict:
    try:
        result = runner(command, capture_output=True, text=True, timeout=timeout, check=False)
        return {
            "execution": "completed",
            "exit_code": result.returncode,
            "stdout": (result.stdout or "")[:4000],
            "stderr": (result.stderr or "")[:8000],
        }
    except subprocess.TimeoutExpired as error:
        return {
            "execution": "timed_out",
            "exit_code": None,
            "stdout": str(error.stdout or "")[:4000],
            "stderr": str(error.stderr or "")[:8000],
        }
    except OSError as error:
        return {
            "execution": "launch_failed",
            "exit_code": None,
            "stdout": "",
            "stderr": str(error)[:4000],
        }


def _text(observation: dict) -> str:
    return (observation.get("stdout", "") + "\n" + observation.get("stderr", "")).lower()


def _header_status(observation: dict) -> str:
    if observation["execution"] == "timed_out":
        return "header_probe_timed_out"
    if observation["execution"] == "launch_failed":
        return "compiler_launch_failed"
    if observation["exit_code"] == 0:
        return "foundation_header_available"
    output = _text(observation)
    if "foundation/foundation.h" in output and any(
        marker in output for marker in ("file not found", "no such file", "not found")
    ):
        return "foundation_header_not_found"
    return "header_probe_failed"


def _link_status(observation: dict, output: Path) -> tuple[str, dict]:
    if observation["execution"] == "timed_out":
        return "framework_link_timed_out", {"exists": output.is_file()}
    if observation["execution"] == "launch_failed":
        return "linker_launch_failed", {"exists": output.is_file()}
    if observation["exit_code"] != 0:
        text = _text(observation)
        if re.search(r"framework.{0,80}(not found|could not be found)|(?:not found|could not be found).{0,80}framework", text):
            return "foundation_framework_not_found", {"exists": output.is_file()}
        return "framework_link_failed", {"exists": output.is_file()}
    if not output.is_file():
        return "framework_link_output_missing", {"exists": False}

    data = output.read_bytes()
    is_macho = len(data) >= 16 and data[:4] == MACHO_64_LE
    cpu_type = struct.unpack("<I", data[4:8])[0] if len(data) >= 8 else None
    file_type = struct.unpack("<I", data[12:16])[0] if len(data) >= 16 else None
    valid = is_macho and cpu_type == CPU_TYPE_X86_64 and file_type == MH_DYLIB
    return (
        "foundation_framework_linked" if valid else "framework_link_output_not_expected_macho",
        {
            "exists": True,
            "size_bytes": len(data),
            "macho_64_le": is_macho,
            "cpu_type": cpu_type,
            "file_type": file_type,
            "x86_64_dylib": valid,
        },
    )


def probe_foundation_framework(
    clang_path: str | None = None,
    runner: Callable = subprocess.run,
) -> dict:
    compiler = clang_path if clang_path is not None else shutil.which("clang")
    report = {
        "schema_version": 1,
        "compiler": compiler,
        "target": TARGET,
        "sdkroot_supplied": False,
        "apple_sdk_used": False,
        "framework": "Foundation",
        "header_status": "not_run",
        "header_probe": None,
        "link_status": "not_run",
        "link_dry_run": None,
        "link_attempt": None,
        "link_output": {
            "exists": False,
            "macho_64_le": False,
            "cpu_type": None,
            "file_type": None,
            "x86_64_dylib": False,
        },
        "status": "compiler_not_found" if not compiler else "not_run",
        "limitations": [
            "This probe checks one Foundation header and one minimal dylib link request only.",
            "It does not validate framework APIs, ABI compatibility, signing, loading, execution, or Xcode.",
            "A missing header or framework is an observation about this exact runner and compiler configuration.",
        ],
    }
    if not compiler:
        return report

    with tempfile.TemporaryDirectory(prefix="xcodebridge-foundation-link-") as temporary:
        root = Path(temporary)
        header_source = root / "foundation_header_probe.m"
        link_source = root / "foundation_link_probe.c"
        output = root / "libXcodeBridgeFoundationProbe.dylib"
        header_source.write_text(HEADER_SOURCE, encoding="utf-8")
        link_source.write_text(LINK_SOURCE, encoding="utf-8")

        header = _run(
            [compiler, "-target", TARGET, "-fsyntax-only", "-x", "objective-c", str(header_source)],
            runner,
            20,
        )
        report["header_probe"] = header
        report["header_status"] = _header_status(header)

        command = [
            compiler,
            "-target", TARGET,
            "-fuse-ld=lld",
            "-nostdlib",
            "-Wl,-dylib",
            "-Wl,-framework,Foundation",
            "-Wl,-install_name,@rpath/libXcodeBridgeFoundationProbe.dylib",
            str(link_source),
            "-o", str(output),
        ]
        dry_run = _run([*command, "-###"], runner, 20)
        report["link_dry_run"] = dry_run
        if dry_run["execution"] == "timed_out":
            report["link_status"] = "driver_dry_run_timed_out"
        elif dry_run["execution"] == "launch_failed":
            report["link_status"] = "compiler_launch_failed"
        elif dry_run["exit_code"] != 0:
            report["link_status"] = "driver_dry_run_failed"
        else:
            attempt = _run(command, runner, 45)
            report["link_attempt"] = attempt
            status, output_info = _link_status(attempt, output)
            report["link_status"] = status
            report["link_output"] = output_info

        header_missing = report["header_status"] == "foundation_header_not_found"
        framework_missing = report["link_status"] == "foundation_framework_not_found"
        if header_missing and framework_missing:
            report["status"] = "foundation_sdk_dependency_missing"
        elif report["header_status"] == "foundation_header_available" and report["link_status"] == "foundation_framework_linked":
            report["status"] = "foundation_header_and_framework_linked"
        else:
            report["status"] = "foundation_probe_inconclusive_or_partial"
        return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="Write the JSON observation to this path")
    args = parser.parse_args()
    report = probe_foundation_framework()
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
