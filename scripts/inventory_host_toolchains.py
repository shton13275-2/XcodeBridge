#!/usr/bin/env python3
"""Read-only inventory of host compiler commands and SDK directory candidates."""

from __future__ import annotations

import argparse
import json
import os
import platform
import shutil
import subprocess
from pathlib import Path
from typing import Callable


VERSION_ARGS = {
    "clang": ["--version"],
    "clang++": ["--version"],
    "clang-cl": ["--version"],
    "gcc": ["--version"],
    "g++": ["--version"],
    "swift": ["--version"],
    "swiftc": ["--version"],
    "ld": ["--version"],
    "ld.lld": ["--version"],
    "lld": ["--version"],
    "ld64": ["-v"],
    "ld64.lld": ["--version"],
    "ld64.exe": ["-v"],
    "ld64.lld.exe": ["--version"],
    "cl": ["/Bv"],
}
COMMANDS = tuple(VERSION_ARGS)
SDK_ENV_VARS = (
    "SDKROOT",
    "DEVELOPER_DIR",
    "WindowsSdkDir",
    "WindowsSDKVersion",
    "VCToolsInstallDir",
    "UniversalCRTSdkDir",
)


def _run_version(path: str, args: list[str], runner: Callable = subprocess.run) -> dict:
    try:
        result = runner(
            [path, *args],
            capture_output=True,
            text=True,
            timeout=8,
            check=False,
        )
        output = "\\n".join(part for part in (result.stdout, result.stderr) if part).strip()
        return {
            "exit_code": result.returncode,
            "output": output[:4000],
            "timed_out": False,
        }
    except subprocess.TimeoutExpired as error:
        output = error.stdout or ""
        if isinstance(output, bytes):
            output = output.decode("utf-8", errors="replace")
        return {"exit_code": None, "output": str(output)[:4000], "timed_out": True}
    except OSError as error:
        return {"exit_code": None, "output": str(error), "timed_out": False}


def _candidate_sdk_paths(env: dict[str, str], system: str) -> list[Path]:
    candidates: set[Path] = set()
    for key in SDK_ENV_VARS:
        value = env.get(key)
        if value:
            candidates.add(Path(value))
    if system == "Windows":
        program_files_x86 = env.get("ProgramFiles(x86)", "C:/Program Files (x86)")
        kits = Path(program_files_x86) / "Windows Kits" / "10"
        candidates.update((kits / "Include", kits / "Lib"))
        program_files = env.get("ProgramFiles", "C:/Program Files")
        candidates.add(Path(program_files) / "Microsoft Visual Studio")
    elif system == "Darwin":
        candidates.update((
            Path("/Library/Developer/CommandLineTools/SDKs"),
            Path("/Applications/Xcode.app/Contents/Developer/Platforms"),
        ))
    elif system == "Linux":
        candidates.update((
            Path("/usr/include"),
            Path("/usr/local/include"),
            Path("/usr/lib/llvm"),
            Path("/usr/local/swift/usr"),
        ))
    return sorted(candidates, key=lambda item: str(item).lower())


def inventory_host(
    which: Callable[[str], str | None] = shutil.which,
    runner: Callable = subprocess.run,
    env: dict[str, str] | None = None,
    system: str | None = None,
) -> dict:
    current_env = dict(os.environ if env is None else env)
    current_system = system or platform.system()
    commands = {}
    for name, version_args in VERSION_ARGS.items():
        path = which(name)
        entry = {"path": path, "available": path is not None}
        if path is not None:
            entry["version_probe"] = _run_version(path, version_args, runner)
        commands[name] = entry

    sdk_paths = []
    for path in _candidate_sdk_paths(current_env, current_system):
        sdk_paths.append({
            "path": str(path),
            "exists": path.exists(),
            "is_directory": path.is_dir(),
        })

    return {
        "schema_version": 2,
        "host": {
            "system": current_system,
            "release": platform.release(),
            "machine": platform.machine(),
            "python": platform.python_version(),
        },
        "commands": commands,
        "sdk_environment": {
            key: current_env[key]
            for key in SDK_ENV_VARS
            if current_env.get(key)
        },
        "sdk_path_candidates": sdk_paths,
        "read_only": True,
        "limitations": [
            "Command discovery and version output do not prove a compiler can compile or link a target.",
            "Directory presence does not prove an SDK is complete, licensed for this use, or compatible with Apple frameworks.",
            "This inventory does not download, install, or modify tools or SDKs.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="Write the JSON report to this path")
    args = parser.parse_args()
    report = inventory_host()
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
