"""Debug a native Swift ELF and separately inspect its Darwin build with LLDB."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

SOURCE = Path(__file__).resolve().parents[1] / "xb15.swift"


def native_checks(output):
    # Require observations from LLDB and the program, in order. An echoed
    # command or a source listing containing print(...) cannot satisfy them.
    patterns = {
        "stopped": r"stop reason = breakpoint 1\.1\b",
        "variable": r"^\s*\((?:Swift\.)?Int\) observed = 42\s*$",
        "marker": r"^XB15_SWIFT_OK$",
        "exited": r"^Process \d+ exited with status = 0\b",
    }
    checks = {}
    for name, pattern in patterns.items():
        match = re.search(pattern, output, re.MULTILINE)
        checks[name] = match is not None
        if match:
            output = output[match.end():]
    return checks


def macho_checks(output):
    return {
        "main_symbol": bool(re.search(r"Summary: swift-xb15`_?main\b", output)),
        "resolved_breakpoint": bool(re.search(
            r"^Breakpoint 1: where = swift-xb15`_?main\b.*address = 0x[0-9a-fA-F]+",
            output, re.MULTILINE)),
    }


def run(lldb, binary, commands, validate):
    args = [str(lldb), "--batch", "--no-lldbinit", "--no-use-colors"]
    for command in commands:
        args.extend(["-o", command])
    args.extend(["--", str(binary)])
    try:
        result = subprocess.run(args, capture_output=True, text=True, errors="replace", timeout=60)
        checks = validate(result.stdout)
        passed = result.returncode == 0 and all(checks.values())
        return {"status": "passed" if passed else "failed", "checks": checks,
                "exit_code": result.returncode, "stdout": result.stdout[-8192:],
                "stderr": result.stderr[-2048:]}
    except (OSError, subprocess.TimeoutExpired) as error:
        return {"status": "failed", "error": str(error)}


def probe(lldb, elf, macho):
    source = SOURCE.read_bytes()
    line = source.decode("ascii").splitlines().index("    if observed == 42 {") + 1
    native = run(lldb, elf, [
        "settings set target.disable-aslr false",
        f"breakpoint set --file {SOURCE.name} --line {line}",
        "run", "frame variable observed", "continue"], native_checks)
    static = run(lldb, macho, ["image lookup --name main", "breakpoint set --name main"],
                 macho_checks)
    return {"source_sha256": hashlib.sha256(source).hexdigest(),
            "macho_sha256": hashlib.sha256(macho.read_bytes()).hexdigest(),
            "native_debug": native, "macho_static": static}


if __name__ == "__main__":
    result = json.dumps(probe(*map(Path, sys.argv[1:4])), indent=2)
    Path(sys.argv[4]).write_text(result + "\n")
    print(result)
