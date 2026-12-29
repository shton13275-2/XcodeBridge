"""Exercise only the open-source Darling Nightly's bundled Swift tools."""
import argparse
import json
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import tempfile

FIXTURES = {"basic": "XCODEBRIDGE_XB11_SWIFT_OK",
            "foundation": "XCODEBRIDGE_XB11_FOUNDATION_OK"}
TIMEOUT = 180


def command(darling, argv, runner=subprocess.run):
    try:
        result = runner([darling, "shell", "/bin/sh", "-c", shlex.join(argv)],
                        capture_output=True, text=True, timeout=TIMEOUT, check=False)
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


def probe(darling, sources, runner=subprocess.run):
    def run(*args):
        return command(darling, list(args), runner)
    report = {"compiler": {}, "fixtures": {name: {"status": "blocked_compiler"} for name in FIXTURES}}
    discovery = run("command", "-v", "swiftc")
    version = run("swiftc", "--version")
    report["compiler"] = {"discovery": discovery, "version": version}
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
            compiled = run("swiftc", guest_source, "-o", guest_binary)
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
