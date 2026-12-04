import tempfile
import unittest
from pathlib import Path

from scripts import probe_host_darwin_object as probe


class HostDarwinObjectProbeTests(unittest.TestCase):
    def test_reports_missing_compiler_without_claiming_failure_of_source(self):
        result = probe.probe_darwin_object(clang_path=None)
        self.assertEqual(result["status"], "compiler_not_found")
        self.assertFalse(result["apple_sdk_used"])

    def test_reports_success_only_for_x86_64_macho_object(self):
        def fake_runner(command, **kwargs):
            output = Path(command[command.index("-o") + 1])
            output.write_bytes(
                probe.MACHO_64_LE
                + probe.CPU_TYPE_X86_64.to_bytes(4, "little")
                + bytes(20)
            )
            return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()

        result = probe.probe_darwin_object("clang", runner=fake_runner)
        self.assertEqual(result["status"], "darwin_macho_object_generated")
        self.assertTrue(result["object"]["macho_64_le"])
        self.assertTrue(result["object"]["x86_64"])
        self.assertEqual(result["target"], "x86_64-apple-macosx13.0")

    def test_compile_failure_is_an_observation_not_a_pass(self):
        def fake_runner(_command, **kwargs):
            return type("Result", (), {"returncode": 1, "stdout": "", "stderr": "unsupported target"})()

        result = probe.probe_darwin_object("clang", runner=fake_runner)
        self.assertEqual(result["status"], "compile_failed")
        self.assertFalse(result["object"]["exists"])

    def test_rejects_non_macho_output(self):
        def fake_runner(command, **kwargs):
            Path(command[command.index("-o") + 1]).write_bytes(b"not an object")
            return type("Result", (), {"returncode": 0, "stdout": "", "stderr": ""})()

        result = probe.probe_darwin_object("clang", runner=fake_runner)
        self.assertEqual(result["status"], "output_not_expected_macho")

    def test_reports_timeout(self):
        import subprocess

        def fake_runner(*_args, **_kwargs):
            raise subprocess.TimeoutExpired("clang", 30)

        result = probe.probe_darwin_object("clang", runner=fake_runner)
        self.assertEqual(result["status"], "compile_timed_out")


if __name__ == "__main__":
    unittest.main()
