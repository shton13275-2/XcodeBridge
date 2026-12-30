"""Explicit opt-in launch of a local app through an installed Darling runtime."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import shlex

from xcodebridge.app_preflight import preflight


def launch(bundle, darling, timeout):
    bundle = Path(bundle).resolve(strict=True)
    report = preflight(bundle)
    if report["inventory"]["parse_errors"]:
        return {"status": "preflight_failed", "preflight": report}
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
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--darling", type=Path, default=Path("/opt/darling/bin/darling"))
    parser.add_argument("--timeout", type=int, default=30)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--execute", action="store_true", required=True)
    args = parser.parse_args()
    if not 1 <= args.timeout <= 300:
        parser.error("timeout must be 1–300 seconds")
    if os.geteuid() == 0:
        parser.error("run as an unprivileged user")
    report = launch(args.bundle, args.darling, args.timeout)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(report["status"] != "exited" or report.get("exit_code") != 0)


if __name__ == "__main__":
    raise SystemExit(main())
