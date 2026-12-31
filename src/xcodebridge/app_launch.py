"""Explicit opt-in launch of a local app through an installed Darling runtime."""
import argparse
import json
import os
import plistlib
from pathlib import Path
import subprocess
import shlex
import re

from xcodebridge.app_preflight import preflight

VIMAGE_ABORT = re.compile(r"vImage: (?:vImageDecodeVectorHalf|vImageEncodeVectorHalf) is not implemented")


def guest_developer_dir(bundle):
    root = Path(bundle).resolve(strict=True)
    developer = (root / "Contents/Developer").resolve(strict=True)
    if not developer.is_relative_to(root) or not developer.is_dir():
        raise ValueError("Developer directory must be contained in the selected bundle")
    return "/Volumes/SystemRoot" + str(developer)


def guest_command(darling, executable, developer=None, args=()):
    command = "exec " + shlex.join([executable, *args])
    if developer is not None:
        command = "export DEVELOPER_DIR=" + shlex.quote(developer) + "; " + command
    return [str(darling), "shell", "/bin/sh", "-c", command]


def probe_guest_toolchain(darling, developer):
    """Observe the guest xcrun resolver without requiring it for GUI launch."""
    command = guest_command(darling, "/usr/bin/xcrun", developer, ("--find", "swiftc"))
    try:
        run = subprocess.run(command, capture_output=True, timeout=15)
        return {"status": "resolved" if run.returncode == 0 and run.stdout.strip() else "failed",
                "exit_code": run.returncode, "stdout": run.stdout.decode("utf-8", "replace"),
                "stderr": run.stderr.decode("utf-8", "replace")}
    except subprocess.TimeoutExpired:
        return {"status": "timeout", "exit_code": None}
    except OSError as error:
        return {"status": "launcher_error", "error": str(error)}


def compare_guest_toolchains(darling, developer):
    """Compare explicit developer dirs; lookup success is not compiler or GUI success."""
    def observe(executable, root, args):
        try:
            run = subprocess.run(guest_command(darling, executable, root, args),
                                 capture_output=True, timeout=5)
            return {"exit_code": run.returncode, "stdout": run.stdout.decode("utf-8", "replace")[:2048],
                    "stderr": run.stderr.decode("utf-8", "replace")[:2048]}
        except (OSError, subprocess.TimeoutExpired):
            return {"exit_code": None, "stdout": "", "stderr": ""}
    def lookup(executable, root, name):
        result = observe(executable, root, ("--find", name))
        path = result["stdout"].strip()
        from pathlib import PurePosixPath
        parsed = PurePosixPath(path)
        result["inside_selected_developer"] = (
            result["exit_code"] == 0 and len(path.splitlines()) == 1
            and parsed.is_absolute() and ".." not in parsed.parts
            and parsed.name == name and parsed.is_relative_to(PurePosixPath(root)))
        return result

    routes = {}
    for name, root in (("xcode", developer), ("apple_clt", "/Library/Developer/CommandLineTools"),
                       ("darling_clt", "/Library/Developer/DarlingCLT")):
        route = {"selection": observe("/usr/bin/xcode-select", root, ("-p",))}
        route["shim"] = {tool: lookup("/usr/bin/xcrun", root, tool)
                         for tool in ("swiftc", "clang", "xcodebuild")}
        direct = root + "/usr/bin/xcrun"
        route["direct_present"] = observe("/bin/test", root, ("-x", direct))["exit_code"] == 0
        if route["direct_present"]:
            route["direct"] = {tool: lookup(direct, root, tool)
                               for tool in ("swiftc", "clang", "xcodebuild")}
        if name == "xcode":
            route["bundled_version"] = {}
            for tool, relative, flag in (
                ("swiftc", "Toolchains/XcodeDefault.xctoolchain/usr/bin/swiftc", "--version"),
                ("clang", "Toolchains/XcodeDefault.xctoolchain/usr/bin/clang", "--version"),
                ("xcodebuild", "usr/bin/xcodebuild", "-version")):
                executable = root + "/" + relative
                if observe("/bin/test", root, ("-x", executable))["exit_code"] == 0:
                    route["bundled_version"][tool] = observe(executable, root, (flag,))
        routes[name] = route
    return routes


def toolchain_comparison_summary(routes):
    """Report only structured statuses in shared CI artifacts, not tool output or paths."""
    return {name: {
        "selection_exit_code": route["selection"]["exit_code"],
        "direct_present": route["direct_present"],
        **{entry: {tool: {"exit_code": result["exit_code"],
                          "inside_selected_developer": result["inside_selected_developer"]}
                   for tool, result in route[entry].items()}
           for entry in ("shim", "direct") if entry in route},
        "bundled_version": {tool: result["exit_code"]
                            for tool, result in route.get("bundled_version", {}).items()},
    } for name, route in routes.items()}


def launch(bundle, darling, timeout, *, entry_only=False, bundle_developer_dir=False,
           probe_toolchain=False, compare_toolchains=False):
    if not 1 <= timeout <= 300:
        raise ValueError("timeout must be 1–300 seconds")
    try:
        bundle = Path(bundle).resolve(strict=True)
        report = preflight(bundle, entry_only=entry_only)
        developer = guest_developer_dir(bundle) if bundle_developer_dir else None
    except (OSError, ValueError, plistlib.InvalidFileException) as error:
        return {"status": "preflight_failed", "error": str(error), "runtime_verified": False}
    if report["inventory"]["parse_errors"] or not report["entry_x86_64_executable"]:
        return {"status": "preflight_failed", "preflight": report, "runtime_verified": False}
    executable = bundle / report["entry"]
    guest_entry = "/Volumes/SystemRoot" + str(executable)
    command = guest_command(darling, guest_entry, developer)
    result = {"preflight": report, "command": command, "runtime_verified": False,
              "guest_developer_dir": developer}
    if probe_toolchain and developer:
        result["guest_toolchain"] = probe_guest_toolchain(darling, developer)
    if compare_toolchains and developer:
        result["toolchain_comparison"] = compare_guest_toolchains(darling, developer)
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
    if "developer path" in stderr and "xcrun" in stderr:
        result["diagnostic"] = "reported_invalid_developer_path"
    elif "Library not loaded:" in stderr or "library not found for" in stderr:
        result["diagnostic"] = "reported_missing_library"
    elif "Symbol not found:" in stderr:
        result["diagnostic"] = "reported_missing_symbol"
    elif VIMAGE_ABORT.search(stderr):
        result["diagnostic"] = "reported_vimage_unimplemented"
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
    parser.add_argument("--bundle-developer-dir", action="store_true")
    parser.add_argument("--probe-toolchain", action="store_true")
    parser.add_argument("--compare-toolchains", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.timeout <= 300:
        parser.error("timeout must be 1–300 seconds")
    if os.geteuid() == 0:
        parser.error("run as an unprivileged user")
    if (args.probe_toolchain or args.compare_toolchains) and not args.bundle_developer_dir:
        parser.error("toolchain probes require --bundle-developer-dir")
    report = launch(args.bundle, args.darling, args.timeout, entry_only=args.entry_only,
                    bundle_developer_dir=args.bundle_developer_dir, probe_toolchain=args.probe_toolchain,
                    compare_toolchains=args.compare_toolchains)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(report["status"] != "exited" or report.get("exit_code") != 0)



def diagnostic_lines(stderr):
    """Return bounded loader diagnostics, not arbitrary application output."""
    pattern = re.compile(r"(?:Symbol not found:|Library not loaded:|Referenced from:|Expected in:|library not found for|xcrun:|Reason:)", re.I)
    lines = []
    for line in stderr.splitlines():
        if pattern.search(line) or VIMAGE_ABORT.search(line):
            line = re.sub(r"/(?:Volumes/SystemRoot/)?home/xb16ci/xb17\.[^/\s]+", "<stage>", line)
            line = "".join(c for c in line if c.isprintable())[:1024]
            lines.append(line)
            if len(lines) >= 24:
                break
    return lines

if __name__ == "__main__":
    raise SystemExit(main())
