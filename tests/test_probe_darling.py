import subprocess
import tempfile
import unittest
from pathlib import Path

from scripts.probe_darling import (
    DARLING_COMMAND_TIMEOUT_SECONDS,
    EXPECTED_EXIT_CODE,
    SUCCESS_TOKEN,
    inspect_host,
    run_probe,
    validate_macho,
)


class DarlingHostDetectionTests(unittest.TestCase):
    def test_supported_native_linux_x64(self):
        result = inspect_host("Linux", "x86_64", "6.8.0-generic", {})
        self.assertTrue(result["supported_host"])
        self.assertFalse(result["wsl_detected"])

    def test_supported_wsl2(self):
        result = inspect_host(
            "Linux",
            "x86_64",
            "5.15.167.4-microsoft-standard-WSL2",
            {"WSL_DISTRO_NAME": "Ubuntu"},
        )
        self.assertTrue(result["supported_host"])
        self.assertTrue(result["wsl2_detected"])

    def test_wsl1_is_not_supported(self):
        result = inspect_host(
            "Linux", "x86_64", "4.4.0-Microsoft", {"WSL_DISTRO_NAME": "Ubuntu"}
        )
        self.assertFalse(result["supported_host"])
        self.assertTrue(any("WSL1" in reason for reason in result["reasons"]))

    def test_old_kernel_is_not_supported(self):
        result = inspect_host("Linux", "x86_64", "4.19.0", {})
        self.assertFalse(result["supported_host"])

    def test_non_x64_linux_is_not_supported(self):
        result = inspect_host("Linux", "aarch64", "6.8.0", {})
        self.assertFalse(result["supported_host"])


class DarlingProbeTests(unittest.TestCase):
    def make_fixture(self, root):
        fixture = root / "probe"
        fixture.write_bytes(bytes.fromhex("cffaedfe07000001") + b"fixture")
        return fixture

    def test_validate_macho_magic_and_architecture(self):
        with tempfile.TemporaryDirectory() as directory:
            valid, detail = validate_macho(self.make_fixture(Path(directory)))
            self.assertTrue(valid)
            self.assertEqual(detail, "cffaedfe")

    def test_reject_non_macho(self):
        with tempfile.TemporaryDirectory() as directory:
            fixture = Path(directory) / "probe"
            fixture.write_bytes(b"MZ00")
            valid, detail = validate_macho(fixture)
            self.assertFalse(valid)
            self.assertIn("expected little-endian 64-bit Mach-O", detail)

    def test_reject_wrong_architecture(self):
        with tempfile.TemporaryDirectory() as directory:
            fixture = Path(directory) / "probe"
            fixture.write_bytes(bytes.fromhex("cffaedfe0c000001"))
            valid, detail = validate_macho(fixture)
            self.assertFalse(valid)
            self.assertIn("expected x86_64 CPU type", detail)

    def test_probe_passes_with_darwin_runtime_and_expected_fixture_result(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture = self.make_fixture(root)
            calls = []
            timeouts = []

            def fake_runner(command, **kwargs):
                calls.append(command)
                timeouts.append(kwargs["timeout"])
                if len(calls) == 1:
                    return subprocess.CompletedProcess(command, 0, "Darwin\n", "")
                return subprocess.CompletedProcess(
                    command, EXPECTED_EXIT_CODE, SUCCESS_TOKEN + "\n", ""
                )

            result = run_probe(fixture, "darling", runner=fake_runner, temp_root=root)
            self.assertEqual(result["status"], "passed")
            self.assertEqual(len(calls), 2)
            self.assertEqual(calls[0], ["darling", "shell", "uname"])
            self.assertIn("/Volumes/SystemRoot", calls[1][2])
            self.assertEqual(timeouts, [DARLING_COMMAND_TIMEOUT_SECONDS] * 2)

    def test_probe_rejects_non_darwin_shell(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture = self.make_fixture(root)

            def fake_runner(command, **kwargs):
                return subprocess.CompletedProcess(command, 0, "Linux\n", "")

            result = run_probe(fixture, "darling", runner=fake_runner, temp_root=root)
            self.assertEqual(result["status"], "runtime_not_ready")

    def test_probe_requires_expected_exit_and_token(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture = self.make_fixture(root)
            calls = []

            def fake_runner(command, **kwargs):
                calls.append(command)
                if len(calls) == 1:
                    return subprocess.CompletedProcess(command, 0, "Darwin\n", "")
                return subprocess.CompletedProcess(command, 0, "unexpected\n", "")

            result = run_probe(fixture, "darling", runner=fake_runner, temp_root=root)
            self.assertEqual(result["status"], "fixture_execution_failed")

    def test_darwin_output_on_startup_timeout_still_attempts_fixture(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture = self.make_fixture(root)
            calls = []

            def fake_runner(command, **kwargs):
                calls.append(command)
                if len(calls) == 1:
                    raise subprocess.TimeoutExpired(
                        command, kwargs["timeout"], output=b"Darwin\n", stderr=b"prefix setup"
                    )
                return subprocess.CompletedProcess(
                    command, EXPECTED_EXIT_CODE, SUCCESS_TOKEN + "\n", ""
                )

            result = run_probe(fixture, "darling", runner=fake_runner, temp_root=root)
            self.assertEqual(result["status"], "passed")
            self.assertTrue(result["darling_uname_command_timed_out"])
            self.assertEqual(len(calls), 2)

    def test_fixture_timeout_preserves_token_but_does_not_claim_success(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture = self.make_fixture(root)
            calls = []

            def fake_runner(command, **kwargs):
                calls.append(command)
                if len(calls) == 1:
                    return subprocess.CompletedProcess(command, 0, "Darwin\n", "")
                raise subprocess.TimeoutExpired(
                    command, kwargs["timeout"], output=(SUCCESS_TOKEN + "\n").encode(),
                    stderr=b"still running"
                )

            result = run_probe(fixture, "darling", runner=fake_runner, temp_root=root)
            self.assertEqual(result["status"], "fixture_execution_timed_out")
            self.assertTrue(result["success_token_seen"])
            self.assertIsNone(result["fixture_exit_code"])

    def test_probe_reports_start_timeout_without_darwin_output(self):
        with tempfile.TemporaryDirectory() as directory:
            fixture = self.make_fixture(Path(directory))

            def fake_runner(command, **kwargs):
                raise subprocess.TimeoutExpired(
                    command,
                    kwargs["timeout"],
                    output=b"startup output",
                    stderr=b"startup warning",
                )

            result = run_probe(fixture, "darling", runner=fake_runner)
            self.assertEqual(result["status"], "runtime_start_failed")
            self.assertEqual(result["timeout_seconds"], 180)
            self.assertEqual(result["partial_stdout"], "startup output")
            self.assertEqual(result["partial_stderr"], "startup warning")


class Wsl2HostDiagnosticTests(unittest.TestCase):
    def test_detects_wsl2_and_reports_environment_fields(self):
        from scripts.inspect_wsl2_host import inspect_environment

        with tempfile.TemporaryDirectory() as directory:
            result = inspect_environment(
                prefix_root=Path(directory),
                env={"WSL_DISTRO_NAME": "Ubuntu"},
                system="Linux",
                machine="x86_64",
                release="6.6.87.2-microsoft-standard-WSL2",
                proc_version="6.6.87.2-microsoft-standard-WSL2",
            )
        self.assertTrue(result["host"]["wsl_detected"])
        self.assertTrue(result["host"]["wsl2_detected"])
        self.assertEqual(result["host"]["wsl_distro_name"], "Ubuntu")
        self.assertIn("directory_entry_d_type", result["prefix_filesystem"])
        self.assertIn("extended_attributes", result["prefix_filesystem"])

    def test_does_not_classify_wsl1_as_wsl2(self):
        from scripts.inspect_wsl2_host import inspect_environment

        with tempfile.TemporaryDirectory() as directory:
            result = inspect_environment(
                prefix_root=Path(directory),
                env={"WSL_DISTRO_NAME": "Ubuntu"},
                system="Linux",
                machine="x86_64",
                release="5.10.16.3-microsoft-standard",
                proc_version="5.10.16.3-microsoft-standard",
            )
        self.assertTrue(result["host"]["wsl_detected"])
        self.assertFalse(result["host"]["wsl2_detected"])
        self.assertNotEqual(result["status"], "ready_for_macho_probe")

    def test_reports_architecture_and_kernel_blockers(self):
        from scripts.inspect_wsl2_host import inspect_environment

        with tempfile.TemporaryDirectory() as directory:
            result = inspect_environment(
                prefix_root=Path(directory),
                env={},
                system="Linux",
                machine="aarch64",
                release="4.19.0",
                proc_version="4.19.0",
            )
        self.assertFalse(result["checks"]["x86_64"])
        self.assertFalse(result["checks"]["kernel_5_or_newer"])
        self.assertIn("x86_64", result["blockers"])
        self.assertIn("kernel_5_or_newer", result["blockers"])


    def test_uses_dprefix_environment_when_argument_is_omitted(self):
        from scripts.inspect_wsl2_host import inspect_environment

        with tempfile.TemporaryDirectory() as directory:
            prefix = Path(directory) / "custom-prefix"
            prefix.mkdir()
            result = inspect_environment(
                env={
                    "DPREFIX": str(prefix),
                    "WSL_DISTRO_NAME": "Ubuntu",
                },
                system="Linux",
                machine="x86_64",
                release="6.6.87.2-microsoft-standard-WSL2",
                proc_version="6.6.87.2-microsoft-standard-WSL2",
            )
        self.assertEqual(
            result["prefix_filesystem"]["requested_prefix_root"],
            str(prefix),
        )


if __name__ == "__main__":
    unittest.main()
