import struct
import unittest
from pathlib import Path

from scripts import probe_foundation_framework as probe


MACHO_DYLIB = (
    bytes.fromhex("cffaedfe")
    + struct.pack("<I", probe.CPU_TYPE_X86_64)
    + struct.pack("<I", 3)
    + struct.pack("<I", probe.MH_DYLIB)
    + bytes(16)
)


class FoundationFrameworkProbeTests(unittest.TestCase):
    def test_missing_compiler_is_reported(self):
        result = probe.probe_foundation_framework(clang_path="")
        self.assertEqual(result["status"], "compiler_not_found")
        self.assertIsNone(result["header_probe"])
        self.assertFalse(result["apple_sdk_used"])

    def test_header_and_framework_missing_are_distinguished(self):
        def fake_runner(command, **_kwargs):
            if "-fsyntax-only" in command:
                return type("Result", (), {
                    "returncode": 1, "stdout": "",
                    "stderr": "fatal error: 'Foundation/Foundation.h' file not found",
                })()
            if "-###" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": "ld64.lld"})()
            return type("Result", (), {
                "returncode": 1, "stdout": "",
                "stderr": "ld64.lld: error: framework not found: Foundation",
            })()

        result = probe.probe_foundation_framework("/tools/clang", fake_runner)
        self.assertEqual(result["header_status"], "foundation_header_not_found")
        self.assertEqual(result["link_status"], "foundation_framework_not_found")
        self.assertEqual(result["status"], "foundation_sdk_dependency_missing")

    def test_success_requires_verified_macho_dylib(self):
        def fake_runner(command, **_kwargs):
            if "-fsyntax-only" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()
            if "-###" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": "ld64.lld"})()
            output = Path(command[command.index("-o") + 1])
            output.write_bytes(MACHO_DYLIB)
            return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()

        result = probe.probe_foundation_framework("/tools/clang", fake_runner)
        self.assertEqual(result["header_status"], "foundation_header_available")
        self.assertEqual(result["link_status"], "foundation_framework_linked")
        self.assertEqual(result["status"], "foundation_header_and_framework_linked")
        self.assertTrue(result["link_output"]["x86_64_dylib"])

    def test_framework_link_failure_is_not_claimed_as_missing_sdk(self):
        def fake_runner(command, **_kwargs):
            if "-fsyntax-only" in command:
                return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "syntax failure"})()
            if "-###" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()
            return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "unknown linker error"})()

        result = probe.probe_foundation_framework("/tools/clang", fake_runner)
        self.assertEqual(result["header_status"], "header_probe_failed")
        self.assertEqual(result["link_status"], "framework_link_failed")
        self.assertEqual(result["status"], "foundation_probe_inconclusive_or_partial")

    def test_dry_run_failure_skips_link_attempt(self):
        def fake_runner(command, **_kwargs):
            if "-fsyntax-only" in command:
                return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "Foundation/Foundation.h not found"})()
            return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "unsupported target"})()

        result = probe.probe_foundation_framework("/tools/clang", fake_runner)
        self.assertEqual(result["link_status"], "driver_dry_run_failed")
        self.assertIsNone(result["link_attempt"])

    def test_timeout_is_reported(self):
        def timeout_runner(*_args, **_kwargs):
            raise probe.subprocess.TimeoutExpired("clang", 20)

        result = probe.probe_foundation_framework("/tools/clang", timeout_runner)
        self.assertEqual(result["header_status"], "header_probe_timed_out")
        self.assertEqual(result["link_status"], "driver_dry_run_timed_out")


if __name__ == "__main__":
    unittest.main()
