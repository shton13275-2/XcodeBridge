"""XB16-5: exercise metadata-derived imports in an independent SDK-free Mach-O."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import plistlib
import shutil
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
DARLING = "/opt/darling/bin/darling"
C_SOURCE = r'''
#include "objc.h"
static void report_developer_dir(void) {
    Object system = dlopen("/usr/lib/libSystem.B.dylib", 2);
    if (!system) return;
    const char *(*lookup)(const char *) = (const char *(*)(const char *))dlsym(system, "getenv");
    if (!lookup) return;
    const char *developer = lookup("DEVELOPER_DIR");
    if (developer) {
        puts("DEVELOPER_DIR_OK");
        puts(developer);
    }
}
int main(int argc, char **argv) {
    if (argc == 1) {
        report_developer_dir();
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
    if (argc == 3 && argv[2][0] == '@') {
        typedef void (*Eigen)(char *, char *, int *, double *, int *, double *, double *, int *, int *);
        Eigen fn = (Eigen)dlsym(handle, argv[2] + 1);
        if (!fn) { puts("DSYEV_UNRESOLVED"); return 21; }
        char job = 'N', uplo = 'U';
        int n = 2, lda = 2, lwork = 64, info = -999;
        double matrix[4], values[2], work[64];
        volatile double *m = matrix, *v = values;
        m[0] = 2; m[1] = 1; m[2] = 1; m[3] = 2;
        v[0] = 0; v[1] = 0;
        fn(&job, &uplo, &n, matrix, &lda, values, work, &lwork, &info);
        Object system = dlopen("/usr/lib/libSystem.B.dylib", 2);
        if (system) {
            int (*print)(const char *, ...) = (int (*)(const char *, ...))dlsym(system, "printf");
            if (print) print("DSYEV_RESULT info=%d eigenvalues=%.17g,%.17g\n", info, values[0], values[1]);
        }
        if (info != 0 || !(values[0] > 0.999999999 && values[0] < 1.000000001 &&
                          values[1] > 2.999999999 && values[1] < 3.000000001)) {
            puts("DSYEV_NUMERICAL_FAILED"); return 22;
        }
        puts("DSYEV_NUMERICAL_OK"); return 0;
    }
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


def execute(binary, args, timeout=120):
    command = [DARLING, "shell", "/bin/sh", "-c",
               shlex.join(["/Volumes/SystemRoot" + str(binary), *args])]
    try:
        run = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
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


def bundle_launch(binary, parent):
    """Run our SDK-free probe using the same bundle launch API as XB17."""
    from xcodebridge.app_launch import launch
    app = parent / "XB17 Launch Probe.app"
    entry = app / "Contents/MacOS/Probe"
    entry.parent.mkdir(parents=True)
    (app / "Contents/Developer").mkdir()
    shutil.copy2(binary, entry)
    (app / "Contents/Info.plist").write_bytes(plistlib.dumps({
        "CFBundleIdentifier": "org.xcodebridge.launch-probe",
        "CFBundleExecutable": "Probe", "CFBundleShortVersionString": "1.0"}))
    result = launch(app, DARLING, 120, entry_only=True, bundle_developer_dir=True)
    lines = result.get("stdout", "").splitlines()
    expected_developer = "/Volumes/SystemRoot" + str((app / "Contents/Developer").resolve())
    developer_ok = any(lines[i:i+2] == ["DEVELOPER_DIR_OK", expected_developer]
                       for i in range(len(lines)))
    passed = (result["status"] == "exited" and result.get("exit_code") == 0
              and init_markers(result.get("stdout", "")) and developer_ok)
    return {"status": "passed" if passed else "failed",
            "fixture": "sdk_free_project_bundle", "launch": result,
            "developer_dir_verified": developer_ok,
            "xcode_executed": False}


def init_markers(stdout):
    expected = ["OBJC_OK", "FOUNDATION_OK", "APPKIT_OK"]
    return [x for x in stdout.splitlines() if x in expected] == expected


ACCELERATE = "/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
KNOWN_BLOCKER = "_vImageDecodeVectorHalf"


def probe_accelerate(comparison, binary, execute_probe=None):
    """Probe unique Accelerate imports without calling functions of unknown ABI."""
    if execute_probe is None:
        def execute_probe(binary, args):
            return execute(binary, args, timeout=25)
    source = comparison.get("accelerate_symbols", {"status": "not_collected"})
    findings = list(source.get("findings", []))
    if not any(r["dependency"] == ACCELERATE and r["symbol"] == KNOWN_BLOCKER for r in findings):
        findings.insert(0, {"dependency": ACCELERATE, "symbol": KNOWN_BLOCKER,
                            "weak": False, "consumers": [],
                            "status": "prior_loader_diagnostic_only"})
    findings.sort(key=lambda r: (r["symbol"] != KNOWN_BLOCKER, r["dependency"], r["symbol"]))
    providers, observations = defaultdict(list), []
    for row in findings:
        dep, symbol = row["dependency"], row["symbol"]
        if (not dep.startswith("/System/Library/Frameworks/Accelerate.framework/")
                or not symbol.startswith("_") or len(symbol) < 2
                or len(symbol) > 2048 or any(ord(c) < 32 for c in dep + symbol)):
            observations.append(dict(row, runtime_status="not_tested"))
        else:
            providers[dep].append(row)
    # Bound the added work; surface anything not probed rather than dropping it.
    budget = 16
    for dep, rows in providers.items():
        for start in range(0, len(rows), 64):
            batch = rows[start:start + 64]
            if budget == 0:
                observations.extend(dict(r, runtime_status="not_tested_budget") for r in batch)
                continue
            budget -= 1
            run = execute_probe(binary, [dep, *(r["symbol"][1:] for r in batch)])
            observations.extend(classify(batch, run))
    counts = dict(Counter(r["runtime_status"] for r in observations))
    blocker = next(r for r in observations if r["dependency"] == ACCELERATE and r["symbol"] == KNOWN_BLOCKER)
    print("Accelerate runtime evidence:", counts, "known blocker:", blocker["runtime_status"])
    return {"inventory_status": source["status"], "counts": counts,
            "known_blocker": blocker, "findings": observations,
            "lookup_only": True, "xcode_executed": False}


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
        bundle = bundle_launch(binary, Path(temp))
        accelerate = probe_accelerate(comparison, binary)
        dsyev = {name: execute(binary, [ACCELERATE, "@" + name], timeout=25)
                 for name in ("dsyev_", "dsyev$NEWLAPACK")}
        print("Darling DSYEV reference:", json.dumps(dsyev))
    init_ok = (init["exit_code"] == 0 and not init["timed_out"]
               and init_markers(init["stdout"]))
    all_resolved = all(r["runtime_status"] == "resolved" for r in observations)
    strong_resolved = all(r["runtime_status"] == "resolved" for r in observations if not r["weak"])
    return {"status": "passed" if all_resolved and init_ok and bundle["status"] == "passed" else "failed",
            "xcode_version": comparison["xcode_version"], "counts": dict(Counter(
                r["runtime_status"] for r in observations)),
            "strong_resolved": strong_resolved, "all_resolved": all_resolved,
            "initialization_passed": init_ok, "initialization": init,
            "bundle_launch_probe": bundle,
            "accelerate_symbols": accelerate,
            "dsyev_reference": dsyev,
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

    def test_bundle_launch_requires_markers(self):
        from unittest.mock import patch
        for mode, expected in (("correct", "passed"), ("missing", "failed"), ("wrong", "failed")):
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                binary = root / "probe"
                binary.write_bytes(b"synthetic")
                binary.chmod(0o700)
                app = root / "XB17 Launch Probe.app"
                guest = "/Volumes/SystemRoot" + str((app / "Contents/Developer").resolve())
                stdout = "OBJC_OK\nFOUNDATION_OK\nAPPKIT_OK\n"
                if mode != "missing":
                    stdout = "DEVELOPER_DIR_OK\n" + (guest if mode == "correct" else "/wrong") + "\n" + stdout
                with patch("xcodebridge.app_launch.launch", return_value={
                        "status": "exited", "exit_code": 0, "stdout": stdout}) as launch:
                    result = bundle_launch(binary, root)
                    launch.assert_called_once_with(app, DARLING, 120, entry_only=True,
                                                   bundle_developer_dir=True)
                    self.assertEqual((app / "Contents/MacOS/Probe").read_bytes(), b"synthetic")
                    self.assertEqual(result["status"], expected)
                    self.assertFalse(result["xcode_executed"])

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

