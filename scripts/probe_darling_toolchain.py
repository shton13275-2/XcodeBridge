#!/usr/bin/env python3
"""Inventory and optionally exercise developer CLI tools inside Darling."""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
from pathlib import Path
from typing import Callable

TIMEOUT_SECONDS = 180
TOOLS = ("clang", "swift", "swiftc", "xcodebuild", "xcrun", "xcode-select")
MARKER = "XCODEBRIDGE_TOOLCHAIN|"


def build_guest_script() -> str:
    names = " ".join(TOOLS)
    return r"""
set +e
for tool in """ + names + r"""; do
    path=$(command -v "$tool" 2>/dev/null)
    if [ -n "$path" ]; then
        printf 'XCODEBRIDGE_TOOLCHAIN|tool|%s|%s\n' "$tool" "$path"
    else
        printf 'XCODEBRIDGE_TOOLCHAIN|tool|%s|MISSING\n' "$tool"
    fi
done

if command -v swiftc >/dev/null 2>&1; then
    swiftc_path=$(command -v swiftc)
    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_path_diagnostics_begin\n'
    printf 'resolved_path=%s\n' "$swiftc_path"
    printf '%s\n' '--- path metadata ---'
    ls -ld "$swiftc_path" 2>&1
    printf '%s\n' '--- resolved target ---'
    readlink "$swiftc_path" 2>&1
    printf '%s\n' '--- file type ---'
    file "$swiftc_path" 2>&1
    printf '%s\n' '--- existence and executable bits ---'
    if [ -e "$swiftc_path" ]; then echo 'exists=yes'; else echo 'exists=no'; fi
    if [ -x "$swiftc_path" ]; then echo 'executable=yes'; else echo 'executable=no'; fi
    printf '%s\n' '--- neighboring Swift tools ---'
    swift_bin_dir=$(dirname "$swiftc_path")
    for candidate in "$swift_bin_dir"/*swift* "$swift_bin_dir"/clang*; do
        if [ -e "$candidate" ]; then ls -ld "$candidate"; fi
    done
    printf '%s\n' '--- toolchain directory candidates ---'
    for candidate in /Library/Developer/DarlingCLT/usr/bin /Library/Developer/Toolchains /usr/lib/swift; do
        if [ -d "$candidate" ]; then
            ls -ld "$candidate"
            ls -la "$candidate" 2>&1 | grep -E "swiftc|swift-driver|swift-frontend" || true
        else
            printf 'missing_directory=%s\n' "$candidate"
        fi
    done
    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_path_diagnostics_end\n'

    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_target_diagnostics_begin\n'
    developer_dir=$(xcode-select --print-path 2>/dev/null)
    printf 'selected_developer_dir=%s\n' "$developer_dir"
    if [ -n "$developer_dir" ]; then
        swiftc_target="$developer_dir/usr/bin/swiftc"
        printf 'selected_swiftc_target=%s\n' "$swiftc_target"
        if [ -e "$swiftc_target" ]; then
            printf 'swiftc_target_exists=yes\n'
            ls -ld "$swiftc_target" 2>&1
            file "$swiftc_target" 2>&1
        else
            printf 'swiftc_target_exists=no\n'
            printf 'missing_swiftc_target=%s\n' "$swiftc_target"
        fi
    else
        printf 'swiftc_target_exists=unknown\n'
        printf '%s\n' 'xcode-select did not return a developer directory'
    fi
    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_target_diagnostics_end\n'

    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_version_begin\n'
    swiftc --version 2>&1
    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_version_end\n'

    source_file="/tmp/xcodebridge-swift-probe-$$.swift"
    output_file="/tmp/xcodebridge-swift-probe-$$"
    cat > "$source_file" <<'XCODEBRIDGE_SWIFT'
print("XCODEBRIDGE_SWIFT_EXECUTION_OK")
XCODEBRIDGE_SWIFT
    swiftc "$source_file" -o "$output_file"
    compile_status=$?
    printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_compile_exit|%s\n' "$compile_status"
    if [ "$compile_status" -eq 0 ]; then
        "$output_file"
        run_status=$?
        printf 'XCODEBRIDGE_TOOLCHAIN|swiftc_run_exit|%s\n' "$run_status"
    fi
    rm -f "$source_file" "$output_file"
fi

if command -v clang >/dev/null 2>&1; then
    clang_path=$(command -v clang)
    printf 'XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_begin\n'
    printf 'resolved_path=%s\n' "$clang_path"
    ls -ld "$clang_path" 2>&1
    file "$clang_path" 2>&1
    developer_dir=$(xcode-select --print-path 2>/dev/null)
    printf 'selected_developer_dir=%s\n' "$developer_dir"
    if [ -n "$developer_dir" ]; then
        clang_target="$developer_dir/usr/bin/clang"
        printf 'selected_clang_target=%s\n' "$clang_target"
        if [ -e "$clang_target" ]; then
            printf 'clang_target_exists=yes\n'
            ls -ld "$clang_target" 2>&1
            file "$clang_target" 2>&1
        else
            printf 'clang_target_exists=no\n'
            printf 'missing_clang_target=%s\n' "$clang_target"
        fi
    else
        printf 'clang_target_exists=unknown\n'
    fi
    printf 'XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_end\n'

    printf 'XCODEBRIDGE_TOOLCHAIN|clang_version_begin\n'
    clang --version 2>&1
    printf 'XCODEBRIDGE_TOOLCHAIN|clang_version_end\n'

    source_file="/tmp/xcodebridge-clang-probe.c"
    output_file="/tmp/xcodebridge-clang-probe"
    cat > "$source_file" <<'XCODEBRIDGE_C'
#include <stdio.h>
int main(void) {
    puts("XCODEBRIDGE_CLANG_EXECUTION_OK");
    return 0;
}
XCODEBRIDGE_C
    clang "$source_file" -o "$output_file"
    compile_status=$?
    printf 'XCODEBRIDGE_TOOLCHAIN|clang_compile_exit|%s\n' "$compile_status"
    if [ "$compile_status" -eq 0 ]; then
        "$output_file"
        run_status=$?
        printf 'XCODEBRIDGE_TOOLCHAIN|clang_run_exit|%s\n' "$run_status"
    fi
    rm -f "$source_file" "$output_file"
fi

if command -v xcodebuild >/dev/null 2>&1; then
    printf 'XCODEBRIDGE_TOOLCHAIN|xcodebuild_version_begin\n'
    xcodebuild -version 2>&1
    printf 'XCODEBRIDGE_TOOLCHAIN|xcodebuild_version_end\n'
fi

if command -v xcode-select >/dev/null 2>&1; then
    xcode-select --print-path 2>&1
fi
""".strip()


def parse_observation(stdout: str, stderr: str = "", timed_out: bool = False) -> dict:
    tools = {name: None for name in TOOLS}
    swift_version_lines = []
    clang_version_lines = []
    clang_path_diagnostic_lines = []
    clang_target_exists = None
    clang_compile_exit = None
    clang_run_exit = None
    xcodebuild_version_lines = []
    swiftc_path_diagnostic_lines = []
    swiftc_target_diagnostic_lines = []
    swiftc_target_exists = None
    section = None
    compile_exit = None
    run_exit = None
    for line in stdout.splitlines():
        if line.startswith(MARKER):
            fields = line.split("|")
            marker = fields[1] if len(fields) > 1 else ""
            if marker == "tool" and len(fields) >= 4:
                tools[fields[2]] = None if fields[3] == "MISSING" else fields[3]
            elif marker == "swiftc_path_diagnostics_begin":
                section = "swiftc_path_diagnostics"
            elif marker == "swiftc_path_diagnostics_end":
                section = None
            elif marker == "swiftc_target_diagnostics_begin":
                section = "swiftc_target_diagnostics"
            elif marker == "swiftc_target_diagnostics_end":
                section = None
            elif marker == "swiftc_version_begin":
                section = "swift"
            elif marker == "swiftc_version_end":
                section = None
            elif marker == "clang_path_diagnostics_begin":
                section = "clang_path_diagnostics"
            elif marker == "clang_path_diagnostics_end":
                section = None
            elif marker == "clang_version_begin":
                section = "clang"
            elif marker == "clang_version_end":
                section = None
            elif marker == "clang_compile_exit" and len(fields) >= 3:
                clang_compile_exit = int(fields[2])
            elif marker == "clang_run_exit" and len(fields) >= 3:
                clang_run_exit = int(fields[2])
            elif marker == "xcodebuild_version_begin":
                section = "xcodebuild"
            elif marker == "xcodebuild_version_end":
                section = None
            elif marker == "swiftc_compile_exit" and len(fields) >= 3:
                compile_exit = int(fields[2])
            elif marker == "swiftc_run_exit" and len(fields) >= 3:
                run_exit = int(fields[2])
        elif section == "swift":
            swift_version_lines.append(line)
        elif section == "clang":
            clang_version_lines.append(line)
        elif section == "clang_path_diagnostics":
            clang_path_diagnostic_lines.append(line)
            if line == "clang_target_exists=yes":
                clang_target_exists = True
            elif line == "clang_target_exists=no":
                clang_target_exists = False
        elif section == "swiftc_path_diagnostics":
            swiftc_path_diagnostic_lines.append(line)
        elif section == "swiftc_target_diagnostics":
            swiftc_target_diagnostic_lines.append(line)
            if line == "swiftc_target_exists=yes":
                swiftc_target_exists = True
            elif line == "swiftc_target_exists=no":
                swiftc_target_exists = False
        elif section == "xcodebuild":
            xcodebuild_version_lines.append(line)

    discovery_complete = all(
        f"{MARKER}tool|{name}|" in stdout for name in TOOLS
    )
    swiftc_present = tools["swiftc"] is not None
    if not discovery_complete:
        status = "incomplete"
    elif not swiftc_present:
        status = "swiftc_not_installed"
    elif swiftc_target_exists is False:
        status = "swiftc_toolchain_missing"
    elif "Failed to execute program" in stdout or "Failed to execute program" in stderr:
        status = "swiftc_launch_failed"
    elif compile_exit != 0:
        status = "swiftc_compile_failed" if compile_exit is not None else "swiftc_compile_unconfirmed"
    elif run_exit != 0:
        status = "swiftc_run_failed" if run_exit is not None else "swiftc_run_unconfirmed"
    elif "XCODEBRIDGE_SWIFT_EXECUTION_OK" not in stdout:
        status = "swiftc_output_unconfirmed"
    else:
        status = "swiftc_compile_and_run_passed"

    clang_present = tools["clang"] is not None
    if not discovery_complete:
        clang_status = "incomplete"
    elif not clang_present:
        clang_status = "clang_not_installed"
    elif clang_target_exists is False:
        clang_status = "clang_toolchain_missing"
    elif "Failed to execute program" in "\n".join(clang_version_lines):
        clang_status = "clang_launch_failed"
    elif clang_compile_exit != 0:
        clang_status = "clang_compile_failed" if clang_compile_exit is not None else "clang_compile_unconfirmed"
    elif clang_run_exit != 0:
        clang_status = "clang_run_failed" if clang_run_exit is not None else "clang_run_unconfirmed"
    elif "XCODEBRIDGE_CLANG_EXECUTION_OK" not in stdout:
        clang_status = "clang_output_unconfirmed"
    else:
        clang_status = "clang_compile_and_run_passed"

    return {
        "status": status,
        "clang_status": clang_status,
        "clang_version": "\n".join(clang_version_lines) or None,
        "clang_path_diagnostics": "\n".join(clang_path_diagnostic_lines) or None,
        "clang_target_exists": clang_target_exists,
        "clang_compile_exit_code": clang_compile_exit,
        "clang_run_exit_code": clang_run_exit,
        "clang_success_token_seen": "XCODEBRIDGE_CLANG_EXECUTION_OK" in stdout,
        "timed_out": timed_out,
        "discovery_complete": discovery_complete,
        "tools": tools,
        "swiftc_version": "\n".join(swift_version_lines) or None,
        "swiftc_path_diagnostics": "\n".join(swiftc_path_diagnostic_lines) or None,
        "swiftc_target_diagnostics": "\n".join(swiftc_target_diagnostic_lines) or None,
        "swiftc_target_exists": swiftc_target_exists,
        "swiftc_compile_exit_code": compile_exit,
        "swiftc_run_exit_code": run_exit,
        "swiftc_success_token_seen": "XCODEBRIDGE_SWIFT_EXECUTION_OK" in stdout,
        "xcodebuild_version": "\n".join(xcodebuild_version_lines) or None,
        "stdout": stdout,
        "stderr": stderr,
    }


def run_probe(darling: str, runner: Callable = subprocess.run) -> dict:
    command = [darling, "shell", "/bin/sh", "-c", build_guest_script()]
    try:
        result = runner(
            command, capture_output=True, text=True, timeout=TIMEOUT_SECONDS, check=False
        )
        observation = parse_observation(result.stdout or "", result.stderr or "")
        observation["darling_command_exit_code"] = result.returncode
        return observation
    except subprocess.TimeoutExpired as exc:
        stdout = exc.stdout or ""
        stderr = exc.stderr or ""
        if isinstance(stdout, bytes):
            stdout = stdout.decode("utf-8", errors="replace")
        if isinstance(stderr, bytes):
            stderr = stderr.decode("utf-8", errors="replace")
        observation = parse_observation(stdout, stderr, timed_out=True)
        observation["darling_command_exit_code"] = None
        observation["timeout_seconds"] = TIMEOUT_SECONDS
        return observation
    except OSError as exc:
        return {
            "status": "darling_start_failed",
            "timed_out": False,
            "discovery_complete": False,
            "detail": str(exc),
        }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--darling", default=None, help="Darling executable path")
    parser.add_argument("--output", type=Path, help="Write the JSON report to this path")
    args = parser.parse_args(argv)
    darling = args.darling or shutil.which("darling")
    if not darling:
        report = {"status": "blocked_missing_darling", "darling_executable": None}
    else:
        report = {
            "darling_executable": darling,
            "probe": run_probe(darling),
        }
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    # Missing selected toolchain targets are informational; failed compiler
    # launches, compilations, or executions are real probe failures.
    observation = report.get("probe", {})
    failing_statuses = {
        "darling_start_failed",
        "incomplete",
        "swiftc_launch_failed",
        "swiftc_compile_failed",
        "swiftc_compile_unconfirmed",
        "swiftc_run_failed",
        "swiftc_run_unconfirmed",
        "swiftc_output_unconfirmed",
        "clang_launch_failed",
        "clang_compile_failed",
        "clang_compile_unconfirmed",
        "clang_run_failed",
        "clang_run_unconfirmed",
        "clang_output_unconfirmed",
    }
    return 1 if (
        observation.get("status", report.get("status")) in failing_statuses
        or observation.get("clang_status") in failing_statuses
    ) else 0


if __name__ == "__main__":
    raise SystemExit(main())
