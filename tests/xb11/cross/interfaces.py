"""Fetch public Swift standard-library interfaces from the exact Darling submodule."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

PIN = Path(__file__).with_name("interfaces.json")
BASE = "https://raw.githubusercontent.com/darlinghq/darling-swift"
MODULES = {"Swift", "SwiftOnoneSupport", "_Builtin_float", "_Concurrency",
           "_RegexParser", "_StringProcessing"}
INTERFACE = "x86_64-apple-macos.swiftinterface"


def fetch(target, pin, runner=subprocess.run):
    commit = pin["commit"]
    if not re.fullmatch("[0-9a-f]{40}", commit) or set(pin["modules"]) != MODULES:
        raise ValueError("unexpected Darling Swift commit or module names")
    for name, digest in pin["modules"].items():
        rel = Path(name + ".swiftmodule") / INTERFACE
        url = f"{BASE}/{commit}/stdlib-modules/{rel.as_posix()}"
        result = runner(["curl", "--fail", "--silent", "--show-error", "--proto", "=https",
                         "--max-time", "60", "--retry", "2", url],
                        stdout=subprocess.PIPE, check=True)
        if hashlib.sha256(result.stdout).hexdigest() != digest:
            raise ValueError(f"Swift interface checksum mismatch: {name}")
        (target / rel).parent.mkdir(parents=True, exist_ok=True)
        (target / rel).write_bytes(result.stdout)
        print("Verified", name, digest)


if __name__ == "__main__":
    fetch(Path(sys.argv[1]), json.loads(PIN.read_text()))
