"""Exercise only the open-source Darling Nightly's bundled Swift tools."""
import argparse
import json
from pathlib import Path, PurePosixPath
import shlex
import shutil
import struct
import subprocess
import tempfile

FIXTURES = {"basic": "XCODEBRIDGE_XB11_SWIFT_OK",
            "foundation": "XCODEBRIDGE_XB11_FOUNDATION_OK"}
TIMEOUT = 180


def command(darling, argv, runner=subprocess.run, *, timeout=TIMEOUT):
    try:
        result = runner([darling, "shell", "/bin/sh", "-c", shlex.join(argv)],
                        capture_output=True, text=True, timeout=timeout, check=False)
        return {"exit_code": result.returncode, "stdout": result.stdout,
                "stderr": result.stderr, "timed_out": False}
    except subprocess.TimeoutExpired as exc:
        def decode(value):
            return value.decode(errors="replace") if isinstance(value, bytes) else value or ""
        return {"exit_code": None, "stdout": decode(exc.stdout), "stderr": decode(exc.stderr),
                "timed_out": True}
    except OSError as exc:
        return {"exit_code": None, "stdout": "", "stderr": str(exc), "timed_out": False}


def macho_executable(path):
    try:
        with path.open("rb") as stream:
            header = stream.read(32)
        if len(header) != 32:
            return False
        magic, cpu, _, kind = struct.unpack_from("<IIII", header)
        return (magic, cpu, kind) == (0xfeedfacf, 0x01000007, 2)
    except OSError:
        return False


def marker_passed(result, marker):
    return result["exit_code"] == 0 and not result["timed_out"] and marker in result["stdout"].splitlines()


DARLING_CLT = "/Library/Developer/DarlingCLT"
APPLE_CLT = "/Library/Developer/CommandLineTools"


def resolved_in(result, developer, tool):
    """Reject shims, host PATH leakage, ambiguous output and paths outside the provider."""
    lines = result["stdout"].splitlines()
    if result["exit_code"] != 0 or result["timed_out"] or len(lines) != 1:
        return False
    path = PurePosixPath(lines[0])
    return (path.is_absolute() and ".." not in path.parts
            and path.name == tool and path.is_relative_to(PurePosixPath(developer)))


def compare_routes(darling, runner=subprocess.run):
    routes = {}
    for name, developer in (("default", None), ("darling_clt", DARLING_CLT),
                            ("apple_clt", APPLE_CLT)):
        prefix = ["/usr/bin/env", "DEVELOPER_DIR=" + developer] if developer else [
            "/usr/bin/env", "-u", "DEVELOPER_DIR"]
        def run(*args):
            return command(darling, prefix + list(args), runner, timeout=8)
        route = {"selection": run("/usr/bin/xcode-select", "-p"),
                 "shim": {tool: run("/usr/bin/xcrun", "--find", tool)
                          for tool in ("swiftc", "clang", "ld", "xcodebuild")}}
        if developer:
            direct = developer + "/usr/bin/xcrun"
            route["direct_present"] = run("/bin/test", "-x", direct)["exit_code"] == 0
            if route["direct_present"]:
                route["direct"] = {tool: run(direct, "--find", tool)
                                   for tool in ("swiftc", "clang", "ld", "xcodebuild")}
        routes[name] = route
    return routes


def probe(darling, sources, runner=subprocess.run):
    def run(*args):
        return command(darling, list(args), runner)
    report = {"compiler": {}, "fixtures": {name: {"status": "blocked_compiler"} for name in FIXTURES}}
    discovery = run("command", "-v", "swiftc")
    version = run("swiftc", "--version")
    report["compiler"] = {"discovery": discovery, "version": version}
    # Keep the original baseline, but prefer an explicitly selected DarlingCLT
    # compiler only when lookup proves its provider and execution proves its version.
    route = compare_routes(darling, runner)
    report["developer_routes"] = route
    candidates = route["darling_clt"].get("direct", {})
    compiler = candidates.get("swiftc")
    compiler_prefix = ["swiftc"]
    if compiler and resolved_in(compiler, DARLING_CLT, "swiftc"):
        prefix = ["/usr/bin/env", "DEVELOPER_DIR=" + DARLING_CLT, compiler["stdout"].strip()]
        explicit_version = run(*prefix, "--version")
        report["compiler"]["darling_clt_version"] = explicit_version
        if (explicit_version["exit_code"] == 0 and not explicit_version["timed_out"]
                and "Swift version" in explicit_version["stdout"] + explicit_version["stderr"]):
            compiler_prefix = prefix
            discovery, version = compiler, explicit_version
    report["compiler"]["selected_route"] = "darling_clt" if len(compiler_prefix) > 1 else "default"
    if discovery["exit_code"] != 0:
        report["compiler"]["status"] = "not_confirmed"
        return report
    version_text = version["stdout"] + "\n" + version["stderr"]
    if version["exit_code"] != 0 or version["timed_out"] or "Swift version" not in version_text:
        report["compiler"]["status"] = "launch_failed"
        return report
    report["compiler"]["status"] = "passed"
    with tempfile.TemporaryDirectory(prefix="xb11-swift-") as temporary:
        work = Path(temporary)
        for name, marker in FIXTURES.items():
            source = work / (name + ".swift")
            binary = work / name
            shutil.copy2(sources / source.name, source)
            guest_source = "/Volumes/SystemRoot" + str(source)
            guest_binary = "/Volumes/SystemRoot" + str(binary)
            compiled = run(*compiler_prefix, guest_source, "-o", guest_binary)
            observation = {"compile": compiled, "macho_x86_64_executable": macho_executable(binary)}
            report["fixtures"][name] = observation
            if compiled["exit_code"] != 0 or compiled["timed_out"]:
                observation["status"] = "compile_failed"
            elif not observation["macho_x86_64_executable"]:
                observation["status"] = "invalid_macho"
            else:
                executed = run(guest_binary)
                observation["execute"] = executed
                observation["status"] = "passed" if marker_passed(executed, marker) else "execution_failed"
    return report


def all_passed(report):
    return report["compiler"]["status"] == "passed" and all(
        report["fixtures"][name]["status"] == "passed" for name in FIXTURES)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--darling", required=True)
    parser.add_argument("--sources", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    report = probe(args.darling, args.sources)
    report["status"] = "passed" if all_passed(report) else "not_passed"
    rendered = json.dumps(report, indent=2) + "\n"
    args.output.write_text(rendered)
    print(rendered, end="")
    return 0 if all_passed(report) else 1


if __name__ == "__main__":
    raise SystemExit(main())

