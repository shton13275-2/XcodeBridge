"""XB16-5: exercise metadata-derived imports in an independent SDK-free Mach-O."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
DARLING = "/opt/darling/bin/darling"
C_SOURCE = r'''
#include "objc.h"
int main(int argc, char **argv) {
    if (argc == 1) {
        if (!load_runtime("/System/Library/Frameworks/AppKit.framework/AppKit")) return 10;
        puts("OBJC_OK");
        Object pool = get(cls("NSAutoreleasePool"), "new");
        if (!pool || !equal(string("XB16"), string("XB16"))) return 11;
        puts("FOUNDATION_OK");
        if (!get(cls("NSApplication"), "sharedApplication")) return 12;
        puts("APPKIT_OK");
        ((void (*)(Object, Object))send)(pool, sel("drain"));
        return 0;
    }
    Object handle = dlopen(argv[1], 2);
    if (!handle) { puts("PROVIDER_OPEN_FAILED"); return 20; }
    puts("PROVIDER_OPEN_OK");
    for (int i = 2; i < argc; ++i) {
        if (dlsym(handle, argv[i])) puts("RESOLVED");
        else puts("UNRESOLVED");
    }
    return 0;
}
'''


def groups(report):
    evidence = report["entry_symbols"]
    if evidence["source_status"] != "collected" or evidence["unparsed_lines"] != 0:
        raise ValueError("incomplete import inventory")
    findings = evidence["findings"]
    if not findings or len(findings) > 1024:
        raise ValueError("invalid import count")
    providers, unmapped = defaultdict(list), []
    for row in findings:
        symbol, dependency = row["symbol"], row.get("dependency", "")
        # Mach-O external symbols have one prefix underscore. dlsym does not.
        if (not symbol.startswith("_") or len(symbol) < 2
                or not dependency.startswith(("/usr/lib/", "/System/Library/"))
                or any(ord(c) < 32 for c in symbol + dependency)):
            unmapped.append(dict(row, runtime_status="not_tested"))
        else:
            providers[dependency].append(row)
    return providers, unmapped


def execute(binary, args):
    command = [DARLING, "shell", "/bin/sh", "-c",
               shlex.join(["/Volumes/SystemRoot" + str(binary), *args])]
    try:
        run = subprocess.run(command, capture_output=True, text=True, timeout=120)
        return {"exit_code": run.returncode, "stdout": run.stdout,
                "stderr": run.stderr, "timed_out": False}
    except subprocess.TimeoutExpired as error:
        def decode(value):
            return value.decode(errors="replace") if isinstance(value, bytes) else value or ""
        return {"exit_code": None, "stdout": decode(error.stdout),
                "stderr": decode(error.stderr), "timed_out": True}
    except OSError as error:
        return {"exit_code": None, "stdout": "", "stderr": str(error), "timed_out": False}


def classify(rows, run):
    markers = [line for line in run["stdout"].splitlines()
               if line in ("PROVIDER_OPEN_OK", "PROVIDER_OPEN_FAILED", "RESOLVED", "UNRESOLVED")]
    if (run["exit_code"] == 0 and not run["timed_out"]
            and len(markers) == len(rows) + 1 and markers[0] == "PROVIDER_OPEN_OK"
            and all(m in ("RESOLVED", "UNRESOLVED") for m in markers[1:])):
        return [dict(row, runtime_status=mark.lower()) for row, mark in zip(rows, markers[1:])]
    status = ("provider_open_failed" if run["exit_code"] == 20 and not run["timed_out"]
              and markers == ["PROVIDER_OPEN_FAILED"] else "probe_incomplete")
    return [dict(row, runtime_status=status) for row in rows]


def build(root):
    source, binary = root / "probe.c", root / "probe"
    source.write_text(C_SOURCE)
    subprocess.run(["clang", "-target", "x86_64-apple-macos11", "-ffreestanding",
                    "-fno-stack-protector", "-Wall", "-Wextra", "-Werror", "-c",
                    "-I" + str(ROOT / "tests/xb11/cross"), str(source), "-o", str(root / "probe.o")],
                   check=True, timeout=60)
    subprocess.run(["ld64.lld", "-arch", "x86_64", "-platform_version", "macos", "11.0", "11.0",
                    "-e", "_main", "-L" + str(ROOT / "tests/xb10"), "-lSystem",
                    "-o", str(binary), str(root / "probe.o")], check=True, timeout=60)
    if binary.read_bytes()[:8] != bytes.fromhex("cffaedfe07000001"):
        raise ValueError("compiler did not produce x86_64 Mach-O")
    return binary


def probe(comparison):
    providers, observations = groups(comparison)
    runs = {}
    with tempfile.TemporaryDirectory(prefix="xb16-symbols-") as temp:
        binary = build(Path(temp))
        for dependency, rows in providers.items():
            run = execute(binary, [dependency, *(row["symbol"][1:] for row in rows)])
            runs[dependency] = run
            observations.extend(classify(rows, run))
        init = execute(binary, [])
    init_ok = (init["exit_code"] == 0 and not init["timed_out"]
               and [x for x in init["stdout"].splitlines() if x in
                    ("OBJC_OK", "FOUNDATION_OK", "APPKIT_OK")] ==
               ["OBJC_OK", "FOUNDATION_OK", "APPKIT_OK"])
    all_resolved = all(r["runtime_status"] == "resolved" for r in observations)
    strong_resolved = all(r["runtime_status"] == "resolved" for r in observations if not r["weak"])
    return {"status": "passed" if all_resolved and init_ok else "failed",
            "xcode_version": comparison["xcode_version"], "counts": dict(Counter(
                r["runtime_status"] for r in observations)),
            "strong_resolved": strong_resolved, "all_resolved": all_resolved,
            "initialization_passed": init_ok, "initialization": init,
            "findings": observations, "provider_runs": runs, "xcode_executed": False}


class Tests(unittest.TestCase):
    def test_classify(self):
        rows = [{"symbol": "_a"}, {"symbol": "__b"}]
        run = {"exit_code": 0, "timed_out": False, "stdout": "PROVIDER_OPEN_OK\nRESOLVED\nUNRESOLVED\n"}
        self.assertEqual([r["runtime_status"] for r in classify(rows, run)], ["resolved", "unresolved"])
        self.assertTrue(all(r["runtime_status"] == "probe_incomplete"
                            for r in classify(rows, dict(run, timed_out=True))))
        self.assertTrue(all(r["runtime_status"] == "provider_open_failed" for r in classify(
            rows, dict(run, exit_code=20, stdout="PROVIDER_OPEN_FAILED\n"))))

    def test_groups(self):
        row = {"symbol": "_foo", "dependency": "/usr/lib/libSystem.B.dylib", "weak": False}
        other = dict(row, dependency="@rpath/unknown")
        report = {"entry_symbols": {"source_status": "collected", "unparsed_lines": 0,
                                    "findings": [row, other]}}
        providers, unmapped = groups(report)
        self.assertEqual(list(providers.values()), [[row]])
        self.assertEqual(unmapped[0]["runtime_status"], "not_tested")
        report["entry_symbols"]["unparsed_lines"] = 1
        with self.assertRaises(ValueError):
            groups(report)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("comparison", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = probe(json.loads(args.comparison.read_text()))
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        result = {"status": "failed", "error": str(error), "xcode_executed": False}
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))
    return 0 if result["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
