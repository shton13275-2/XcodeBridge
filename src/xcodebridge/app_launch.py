"""Explicit opt-in launch of a local app through an installed Darling runtime."""
import argparse
import json
import os
import plistlib
from pathlib import Path
import subprocess
import shlex

from xcodebridge.app_preflight import preflight


def launch(bundle, darling, timeout, *, entry_only=False):
    if not 1 <= timeout <= 300:
        raise ValueError("timeout must be 1–300 seconds")
    try:
        bundle = Path(bundle).resolve(strict=True)
        report = preflight(bundle, entry_only=entry_only)
    except (OSError, ValueError, plistlib.InvalidFileException) as error:
        return {"status": "preflight_failed", "error": str(error), "runtime_verified": False}
    if report["inventory"]["parse_errors"] or not report["entry_x86_64_executable"]:
        return {"status": "preflight_failed", "preflight": report, "runtime_verified": False}
    executable = bundle / report["entry"]
    guest_entry = "/Volumes/SystemRoot" + str(executable)
    command = [str(darling), "shell", "/bin/sh", "-c",
               "exec " + shlex.quote(guest_entry)]
    result = {"preflight": report, "command": command, "runtime_verified": False}
    try:
        run = subprocess.run(command, capture_output=True, timeout=timeout)
        result.update(status="exited", exit_code=run.returncode,
                      stdout=run.stdout.decode("utf-8", "replace"),
                      stderr=run.stderr.decode("utf-8", "replace"))
    except subprocess.TimeoutExpired as error:
        result.update(status="timeout", exit_code=None,
                      stdout=(error.stdout or b"").decode("utf-8", "replace"),
                      stderr=(error.stderr or b"").decode("utf-8", "replace"))
    except OSError as error:
        result.update(status="launcher_error", error=str(error))
    # Only classify explicit diagnostics; a timeout or exit code is not proof of boot.
    stderr = result.get("stderr", "")
    if "Library not loaded:" in stderr or "library not found for" in stderr:
        result["diagnostic"] = "reported_missing_library"
    elif "Symbol not found:" in stderr:
        result["diagnostic"] = "reported_missing_symbol"
    elif result["status"] == "timeout":
        result["diagnostic"] = "launcher_timeout"
    elif result["status"] == "launcher_error":
        result["diagnostic"] = "launcher_error"
    elif result.get("exit_code") == 0:
        result["diagnostic"] = "exit_zero_unverified"
    else:
        result["diagnostic"] = "exit_nonzero_unclassified"
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--darling", type=Path, default=Path("/opt/darling/bin/darling"))
    parser.add_argument("--timeout", type=int, default=30)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--execute", action="store_true", required=True)
    parser.add_argument("--entry-only", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.timeout <= 300:
        parser.error("timeout must be 1–300 seconds")
    if os.geteuid() == 0:
        parser.error("run as an unprivileged user")
    report = launch(args.bundle, args.darling, args.timeout, entry_only=args.entry_only)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(report["status"] != "exited" or report.get("exit_code") != 0)


if __name__ == "__main__":
    raise SystemExit(main())
