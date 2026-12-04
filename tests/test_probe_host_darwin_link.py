import struct
import unittest
from pathlib import Path

from scripts import probe_host_darwin_link as probe


MACHO_DYLIB = (
    bytes.fromhex("cffaedfe")
    + struct.pack("<I", probe.CPU_TYPE_X86_64)
    + struct.pack("<I", 3)
    + struct.pack("<I", probe.MH_DYLIB)
    + bytes(16)
)


class HostDarwinLinkProbeTests(unittest.TestCase):
    def test_missing_compiler_is_reported(self):
        result = probe.probe_darwin_link(clang_path="")
        self.assertEqual(result["status"], "compiler_not_found")
        self.assertIsNone(result["dry_run"])
        self.assertFalse(result["apple_sdk_used"])

    def test_successful_minimal_dylib_link_is_verified(self):
        def fake_runner(command, **_kwargs):
            if "-###" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": '"ld64.lld" "-dylib"'})()
            output = Path(command[command.index("-o") + 1])
            output.write_bytes(MACHO_DYLIB)
            return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()

        result = probe.probe_darwin_link("/tools/clang", fake_runner)
        self.assertEqual(result["status"], "darwin_macho_dylib_linked")
        self.assertEqual(result["dry_run"]["status"], "completed")
        self.assertTrue(result["output"]["x86_64_dylib"])
        self.assertEqual(result["output"]["file_type"], probe.MH_DYLIB)
        self.assertFalse(result["system_libraries_used"])

    def test_linker_failure_is_reported_without_claiming_success(self):
        def fake_runner(command, **_kwargs):
            if "-###" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": "ld64.lld"})()
            return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "linker unavailable"})()

        result = probe.probe_darwin_link("/tools/clang", fake_runner)
        self.assertEqual(result["status"], "link_failed")
        self.assertFalse(result["output"]["exists"])

    def test_non_macho_output_is_not_accepted(self):
        def fake_runner(command, **_kwargs):
            if "-###" in command:
                return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()
            output = Path(command[command.index("-o") + 1])
            output.write_bytes(b"not a Mach-O binary")
            return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()

        result = probe.probe_darwin_link("/tools/clang", fake_runner)
        self.assertEqual(result["status"], "output_not_expected_macho")
        self.assertFalse(result["output"]["x86_64_dylib"])

    def test_dry_run_failure_stops_before_link_attempt(self):
        def fake_runner(_command, **_kwargs):
            return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "unsupported target"})()

        result = probe.probe_darwin_link("/tools/clang", fake_runner)
        self.assertEqual(result["status"], "driver_dry_run_failed")
        self.assertIsNone(result["link_attempt"])

    def test_timeout_is_reported(self):
        def timeout_runner(*_args, **_kwargs):
            raise probe.subprocess.TimeoutExpired("clang", 20)

        result = probe.probe_darwin_link("/tools/clang", timeout_runner)
        self.assertEqual(result["status"], "driver_dry_run_timed_out")


if __name__ == "__main__":
    unittest.main()
