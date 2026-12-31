import importlib.util
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("probe", Path(__file__).resolve().parents[1] / "scripts/xb11_swift_probe.py")
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class SwiftProbeTests(unittest.TestCase):
    def test_macho_requires_executable_x86_64(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "binary"
            for cpu, kind, expected in [(0x01000007, 2, True), (0x0100000c, 2, False), (0x01000007, 1, False)]:
                p.write_bytes(struct.pack("<IIII", 0xfeedfacf, cpu, 0, kind) + bytes(16))
                self.assertEqual(probe.macho_executable(p), expected)
            p.write_bytes(b"\x7fELF")
            self.assertFalse(probe.macho_executable(p))

    def test_marker_and_exit_must_match(self):
        result = {"exit_code": 0, "stdout": "OK\n", "timed_out": False}
        self.assertTrue(probe.marker_passed(result, "OK"))
        self.assertFalse(probe.marker_passed(dict(result, stdout="not OK"), "OK"))
        self.assertFalse(probe.marker_passed(dict(result, exit_code=1), "OK"))
        self.assertFalse(probe.marker_passed(dict(result, timed_out=True), "OK"))

    def test_missing_compiler_is_not_success(self):
        def runner(*args, **kwargs):
            return subprocess.CompletedProcess(args, 127, "", "missing")
        report = probe.probe("darling", Path("."), runner)
        self.assertEqual(report["compiler"]["status"], "not_confirmed")
        self.assertFalse(probe.all_passed(report))

    def test_launcher_failure_is_not_success(self):
        def runner(args, **kwargs):
            if args[-1] == "command -v swiftc":
                return subprocess.CompletedProcess(args, 0, "/usr/bin/swiftc\n", "")
            return subprocess.CompletedProcess(args, 1, "", "Failed to execute program")
        report = probe.probe("darling", Path("."), runner)
        self.assertEqual(report["compiler"]["status"], "launch_failed")
        self.assertFalse(probe.all_passed(report))

    def test_lookup_requires_exact_provider_and_no_shim(self):
        base = {"exit_code": 0, "timed_out": False}
        for path, expected in [
                (probe.DARLING_CLT + "/usr/bin/swiftc", True),
                ("/usr/bin/swiftc", False),
                (probe.DARLING_CLT + "/../CommandLineTools/usr/bin/swiftc", False),
                (probe.DARLING_CLT + "/usr/bin/swiftc\nextra", False)]:
            self.assertEqual(probe.resolved_in(dict(base, stdout=path + "\n"),
                                              probe.DARLING_CLT, "swiftc"), expected)

    def test_darling_clt_lookup_alone_does_not_pass(self):
        def runner(args, **kwargs):
            command = args[-1]
            if command == "command -v swiftc":
                return subprocess.CompletedProcess(args, 0, "/usr/bin/swiftc\n", "")
            if command.endswith("/bin/test -x " + probe.DARLING_CLT + "/usr/bin/xcrun"):
                return subprocess.CompletedProcess(args, 0, "", "")
            if command.endswith(probe.DARLING_CLT + "/usr/bin/xcrun --find swiftc"):
                return subprocess.CompletedProcess(args, 0, probe.DARLING_CLT + "/usr/bin/swiftc\n", "")
            return subprocess.CompletedProcess(args, 1, "", "missing")
        report = probe.probe("darling", Path("."), runner)
        self.assertIn("darling_clt_version", report["compiler"])
        self.assertEqual(report["compiler"]["selected_route"], "default")
        self.assertFalse(probe.all_passed(report))

    def test_explicit_compiler_needs_real_fixtures(self):
        import shlex
        def runner(args, **kwargs):
            cmd = shlex.split(args[-1])
            output = ""
            if cmd[-2:] == ["--find", "swiftc"] and cmd[-3] == probe.DARLING_CLT + "/usr/bin/xcrun":
                output = probe.DARLING_CLT + "/usr/bin/swiftc\n"
            elif cmd[-2:] == [probe.DARLING_CLT + "/usr/bin/swiftc", "--version"]:
                output = "Swift version 6.4"
            elif "-o" in cmd:
                path = Path(cmd[-1].removeprefix("/Volumes/SystemRoot"))
                path.write_bytes(struct.pack("<IIII", 0xfeedfacf, 0x01000007, 0, 2) + bytes(16))
            elif cmd[0].startswith("/Volumes/SystemRoot"):
                output = probe.FIXTURES[Path(cmd[0]).name]
            elif cmd[-2:] == ["-x", probe.DARLING_CLT + "/usr/bin/xcrun"]:
                pass
            else:
                return subprocess.CompletedProcess(args, 1, "", "missing")
            return subprocess.CompletedProcess(args, 0, output, "")
        with tempfile.TemporaryDirectory() as directory:
            sources = Path(directory)
            for name in probe.FIXTURES:
                (sources / (name + ".swift")).write_text("// fixture")
            report = probe.probe("darling", sources, runner)
        self.assertEqual(report["compiler"]["selected_route"], "darling_clt")
        self.assertTrue(probe.all_passed(report))

    def test_success_requires_both_fixtures(self):
        report = {"compiler": {"status": "passed"}, "fixtures": {
            "basic": {"status": "passed"}, "foundation": {"status": "compile_failed"}}}
        self.assertFalse(probe.all_passed(report))
        report["fixtures"]["foundation"]["status"] = "passed"
        self.assertTrue(probe.all_passed(report))

if __name__ == "__main__":
    unittest.main()

