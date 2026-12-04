#!/usr/bin/env python3
"""Probe whether host Clang can link a minimal x86_64 Darwin dylib without an Apple SDK."""

from __future__ import annotations

import argparse
import json
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path
from typing import Callable

TARGET = "x86_64-apple-macosx13.0"
SOURCE = "int xcodebridge_darwin_link_probe(void) { return 42; }\n"
MACHO_64_LE = bytes.fromhex("cffaedfe")
CPU_TYPE_X86_64 = 0x01000007
MH_DYLIB = 6


def _run(command: list[str], runner: Callable, timeout: int) -> dict:
    try:
        completed = runner(
            command,
            capture_output=True,
            text=True,
            timeout=timeout,
            check=False,
        )
        return {
            "status": "completed",
            "exit_code": completed.returncode,
            "stdout": (completed.stdout or "")[:4000],
            "stderr": (completed.stderr or "")[:8000],
        }
    except subprocess.TimeoutExpired as error:
        return {
            "status": "timed_out",
            "exit_code": None,
            "stdout": str(error.stdout or "")[:4000],
            "stderr": str(error.stderr or "")[:8000],
        }
    except OSError as error:
        return {
            "status": "launch_failed",
            "exit_code": None,
            "stdout": "",
            "stderr": str(error)[:4000],
        }


def probe_darwin_link(
    clang_path: str | None = None,
    runner: Callable = subprocess.run,
) -> dict:
    compiler = clang_path if clang_path is not None else shutil.which("clang")
    result = {
        "schema_version": 1,
        "compiler": compiler,
        "target": TARGET,
        "link_output": "dylib",
        "apple_sdk_used": False,
        "system_libraries_used": False,
        "status": "compiler_not_found",
        "dry_run": None,
        "link_attempt": None,
        "output": {
            "exists": False,
            "macho_64_le": False,
            "cpu_type": None,
            "file_type": None,
            "x86_64_dylib": False,
        },
        "limitations": [
            "This probe attempts to link one minimal dylib with no Apple SDK or system libraries.",
            "It does not link an application, resolve Apple frameworks, sign, execute, or load the output.",
            "A successful minimal dylib link does not demonstrate a complete Apple toolchain or Xcode compatibility.",
        ],
    }
    if not compiler:
        return result

    with tempfile.TemporaryDirectory(prefix="xcodebridge-darwin-link-") as temporary:
        root = Path(temporary)
        source = root / "probe.c"
        output = root / "libXcodeBridgeProbe.dylib"
        source.write_text(SOURCE, encoding="utf-8")
        command = [
            compiler,
            "-target",
            TARGET,
            "-fuse-ld=lld",
            "-nostdlib",
            "-Wl,-dylib",
            "-Wl,-install_name,@rpath/libXcodeBridgeProbe.dylib",
            str(source),
            "-o",
            str(output),
        ]

        dry_run = _run([*command, "-###"], runner, 20)
        result["dry_run"] = dry_run
        if dry_run["status"] == "timed_out":
            result["status"] = "driver_dry_run_timed_out"
            return result
        if dry_run["status"] == "launch_failed":
            result["status"] = "compiler_launch_failed"
            return result
        if dry_run["exit_code"] != 0:
            result["status"] = "driver_dry_run_failed"
            return result

        link_attempt = _run(command, runner, 45)
        result["link_attempt"] = link_attempt
        if link_attempt["status"] == "timed_out":
            result["status"] = "link_timed_out"
            return result
        if link_attempt["status"] == "launch_failed":
            result["status"] = "linker_launch_failed"
            return result
        if link_attempt["exit_code"] != 0:
            result["status"] = "link_failed"
            return result
        if not output.is_file():
            result["status"] = "output_missing"
            return result

        data = output.read_bytes()
        is_macho = len(data) >= 16 and data[:4] == MACHO_64_LE
        cpu_type = struct.unpack("<I", data[4:8])[0] if len(data) >= 8 else None
        file_type = struct.unpack("<I", data[12:16])[0] if len(data) >= 16 else None
        is_expected = is_macho and cpu_type == CPU_TYPE_X86_64 and file_type == MH_DYLIB
        result["output"] = {
            "exists": True,
            "size_bytes": len(data),
            "macho_64_le": is_macho,
            "cpu_type": cpu_type,
            "file_type": file_type,
            "x86_64_dylib": is_expected,
        }
        result["status"] = "darwin_macho_dylib_linked" if is_expected else "output_not_expected_macho"
        return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="Write the JSON observation to this path")
    args = parser.parse_args()
    report = probe_darwin_link()
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
