#!/usr/bin/env python3
"""Probe whether a host Clang can emit a minimal x86_64 Darwin Mach-O object."""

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
SOURCE = "int xcodebridge_darwin_target_probe(void) { return 42; }\n"
MACHO_64_LE = bytes.fromhex("cffaedfe")
CPU_TYPE_X86_64 = 0x01000007


def probe_darwin_object(
    clang_path: str | None = None,
    runner: Callable = subprocess.run,
) -> dict:
    compiler = clang_path if clang_path is not None else shutil.which("clang")
    result = {
        "schema_version": 1,
        "compiler": compiler,
        "target": TARGET,
        "compile_only": True,
        "apple_sdk_used": False,
        "status": "compiler_not_found",
        "command": [],
        "exit_code": None,
        "stdout": "",
        "stderr": "",
        "object": {"exists": False, "macho_64_le": False, "cpu_type": None},
        "limitations": [
            "This is compile-only object generation; it does not link or execute the object.",
            "No Apple SDK headers, libraries, or frameworks are used.",
            "A Mach-O object does not demonstrate a complete Apple toolchain or Xcode compatibility.",
        ],
    }
    if not compiler:
        return result

    with tempfile.TemporaryDirectory(prefix="xcodebridge-darwin-object-") as temporary:
        root = Path(temporary)
        source = root / "probe.c"
        output = root / "probe.o"
        source.write_text(SOURCE, encoding="utf-8")
        command = [
            compiler,
            "-target",
            TARGET,
            "-Wall",
            "-Wextra",
            "-Werror",
            "-c",
            str(source),
            "-o",
            str(output),
        ]
        result["command"] = command
        try:
            completed = runner(
                command,
                capture_output=True,
                text=True,
                timeout=30,
                check=False,
            )
        except subprocess.TimeoutExpired as error:
            result["status"] = "compile_timed_out"
            result["stdout"] = str(error.stdout or "")[:4000]
            result["stderr"] = str(error.stderr or "")[:4000]
            return result
        except OSError as error:
            result["status"] = "compiler_launch_failed"
            result["stderr"] = str(error)[:4000]
            return result

        result["exit_code"] = completed.returncode
        result["stdout"] = (completed.stdout or "")[:4000]
        result["stderr"] = (completed.stderr or "")[:4000]
        if completed.returncode != 0:
            result["status"] = "compile_failed"
            return result
        if not output.is_file():
            result["status"] = "object_missing"
            return result

        data = output.read_bytes()
        is_macho = len(data) >= 8 and data[:4] == MACHO_64_LE
        cpu_type = struct.unpack("<I", data[4:8])[0] if len(data) >= 8 else None
        result["object"] = {
            "exists": True,
            "size_bytes": len(data),
            "macho_64_le": is_macho,
            "cpu_type": cpu_type,
            "x86_64": cpu_type == CPU_TYPE_X86_64,
        }
        result["status"] = (
            "darwin_macho_object_generated"
            if is_macho and cpu_type == CPU_TYPE_X86_64
            else "output_not_expected_macho"
        )
        return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="Write the JSON observation to this path")
    args = parser.parse_args()
    report = probe_darwin_object()
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
