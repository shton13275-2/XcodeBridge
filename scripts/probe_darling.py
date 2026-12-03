#!/usr/bin/env python3
"""Run a tiny x86_64 Mach-O fixture through an already-installed Darling runtime."""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Callable

X86_64_MACHO_64_MAGIC = bytes.fromhex("cffaedfe")
X86_64_CPU_TYPE = 0x01000007
SUCCESS_TOKEN = "XCODEBRIDGE_DARLING_PROBE_OK"
EXPECTED_EXIT_CODE = 23
DARLING_COMMAND_TIMEOUT_SECONDS = 180


def inspect_host(system=None, machine=None, release=None, env=None):
    system = system or platform.system()
    machine = machine or platform.machine()
    release = release or platform.release()
    env = os.environ if env is None else env
    match = re.match(r"^(\d+)\.(\d+)", release)
    kernel = [int(match.group(1)), int(match.group(2))] if match else None
    linux_x64 = system == "Linux" and machine.lower() in {"x86_64", "amd64"}
    kernel_supported = kernel is not None and tuple(kernel) >= (5, 0)
    lowered = release.lower()
    wsl_detected = "microsoft" in lowered or "WSL_DISTRO_NAME" in env
    wsl2_detected = "wsl2" in lowered or "microsoft-standard" in lowered
    supported = linux_x64 and kernel_supported and (not wsl_detected or wsl2_detected)
    reasons = []
    if system != "Linux":
        reasons.append("Darling requires a Linux host.")
    if system == "Linux" and not linux_x64:
        reasons.append("Darling requires 64-bit x86 Linux (x86_64).")
    if linux_x64 and not kernel_supported:
        reasons.append("Darling requires Linux kernel 5.0 or newer.")
    if wsl_detected and not wsl2_detected:
        reasons.append("WSL1 is not supported by the Darling project; use WSL2.")
    return {
        "supported_host": supported,
        "system": system,
        "machine": machine,
        "kernel_release": release,
        "kernel_version": kernel,
        "wsl_detected": wsl_detected,
        "wsl2_detected": wsl2_detected,
        "reasons": reasons,
    }


def validate_macho(path: Path):
    try:
        with path.open("rb") as stream:
            header = stream.read(8)
    except OSError as exc:
        return False, f"cannot read Mach-O fixture: {exc}"
    if len(header) < 8 or header[:4] != X86_64_MACHO_64_MAGIC:
        return False, f"expected little-endian 64-bit Mach-O, got {header[:4].hex() or 'empty'}"
    cpu_type = int.from_bytes(header[4:8], "little")
    if cpu_type != X86_64_CPU_TYPE:
        return False, f"expected x86_64 CPU type 0x01000007, got 0x{cpu_type:08x}"
    return True, header[:4].hex()


def run_probe(macho_path: Path, darling_executable: str,
              runner: Callable = subprocess.run, temp_root: Path | None = None):
    valid, magic_or_error = validate_macho(macho_path)
    if not valid:
        return {"status": "invalid_fixture", "detail": magic_or_error}
    options = {
        "capture_output": True,
        "text": True,
        "timeout": DARLING_COMMAND_TIMEOUT_SECONDS,
        "check": False,
    }
    def decode_partial(value):
        if value is None:
            return ""
        if isinstance(value, bytes):
            return value.decode("utf-8", errors="replace").strip()
        return str(value).strip()

    startup_command_timed_out = False
    try:
        version = runner([darling_executable, "shell", "uname"], **options)
        uname_output = (version.stdout or "").strip()
        uname_stderr = (version.stderr or "").strip()
        if version.returncode != 0 or "Darwin" not in uname_output.splitlines():
            return {
                "status": "runtime_not_ready",
                "darling_uname_exit_code": version.returncode,
                "darling_uname_stdout": uname_output,
                "darling_uname_stderr": uname_stderr,
            }
    except subprocess.TimeoutExpired as exc:
        uname_output = decode_partial(exc.stdout)
        uname_stderr = decode_partial(exc.stderr)
        if "Darwin" not in uname_output.splitlines():
            return {
                "status": "runtime_start_failed",
                "detail": f"Darling shell startup timed out without confirmed Darwin output after {DARLING_COMMAND_TIMEOUT_SECONDS} seconds.",
                "timeout_seconds": DARLING_COMMAND_TIMEOUT_SECONDS,
                "partial_stdout": uname_output,
                "partial_stderr": uname_stderr,
            }
        # Darwin output proves the command reached the emulated environment,
        # even if the darling client did not terminate before the timeout.
        startup_command_timed_out = True
    except OSError as exc:
        return {
            "status": "runtime_start_failed",
            "detail": f"Unable to start Darling command: {exc}",
        }
    try:
        with tempfile.TemporaryDirectory(
            prefix="xcodebridge-darling-", dir=str(temp_root) if temp_root else None
        ) as temporary_directory:
            host_fixture = Path(temporary_directory) / "darling-cli-probe"
            shutil.copy2(macho_path, host_fixture)
            host_fixture.chmod(0o755)
            guest_fixture = "/Volumes/SystemRoot" + host_fixture.as_posix()
            execution = runner(
                [darling_executable, "shell", guest_fixture],
                **options,
            )
    except subprocess.TimeoutExpired as exc:
        partial_stdout = decode_partial(exc.stdout)
        partial_stderr = decode_partial(exc.stderr)
        return {
            "status": "fixture_execution_timed_out",
            "detail": f"Darling fixture command did not terminate within {DARLING_COMMAND_TIMEOUT_SECONDS} seconds.",
            "macho_magic": magic_or_error,
            "darling_uname": uname_output,
            "darling_uname_command_timed_out": startup_command_timed_out,
            "timeout_seconds": DARLING_COMMAND_TIMEOUT_SECONDS,
            "fixture_exit_code": None,
            "expected_exit_code": EXPECTED_EXIT_CODE,
            "success_token_seen": SUCCESS_TOKEN in partial_stdout,
            "partial_stdout": partial_stdout,
            "partial_stderr": partial_stderr,
        }
    except OSError as exc:
        return {"status": "fixture_execution_failed", "detail": str(exc)}
    stdout = (execution.stdout or "").strip()
    stderr = (execution.stderr or "").strip()
    passed = execution.returncode == EXPECTED_EXIT_CODE and SUCCESS_TOKEN in stdout
    return {
        "status": "passed" if passed else "fixture_execution_failed",
        "macho_magic": magic_or_error,
        "darling_uname": uname_output,
        "darling_uname_command_timed_out": startup_command_timed_out,
        "fixture_exit_code": execution.returncode,
        "expected_exit_code": EXPECTED_EXIT_CODE,
        "success_token_seen": SUCCESS_TOKEN in stdout,
        "stdout": stdout,
        "stderr": stderr,
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--macho", required=True, type=Path,
                        help="x86_64 64-bit Mach-O probe executable")
    parser.add_argument("--darling", default=None,
                        help="path to darling executable; defaults to PATH lookup")
    args = parser.parse_args(argv)
    host = inspect_host()
    darling = args.darling or shutil.which("darling")
    report = {"host": host, "darling_executable": darling}
    valid, detail = validate_macho(args.macho)
    if not valid:
        report["probe"] = {"status": "invalid_fixture", "detail": detail}
        print(json.dumps(report, indent=2, sort_keys=True))
        return 1
    if not host["supported_host"]:
        report["probe"] = {"status": "blocked_host", "detail": host["reasons"]}
        print(json.dumps(report, indent=2, sort_keys=True))
        return 2
    if not darling:
        report["probe"] = {
            "status": "blocked_missing_darling",
            "detail": "Darling is not installed or not present on PATH.",
        }
        print(json.dumps(report, indent=2, sort_keys=True))
        return 2
    report["probe"] = run_probe(args.macho, darling)
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0 if report["probe"]["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
