import subprocess
import unittest
from contextlib import redirect_stdout
from io import StringIO
from unittest.mock import patch

from scripts.probe_darling_toolchain import (
    TOOLS,
    build_guest_script,
    parse_observation,
    run_probe,
)
from scripts import probe_darling_toolchain


class DarlingToolchainProbeTests(unittest.TestCase):
    def test_guest_script_checks_expected_tool_inventory(self):
        script = build_guest_script()
        for tool in TOOLS:
            self.assertIn(tool, script)
        self.assertIn('command -v "$tool"', script)
        self.assertIn("swiftc_compile_exit", script)
        self.assertIn("XCODEBRIDGE_SWIFT_EXECUTION_OK", script)
        self.assertIn("swiftc_path_diagnostics_begin", script)
        self.assertIn("swiftc_target_diagnostics_begin", script)
        self.assertIn('swiftc_target="$developer_dir/usr/bin/swiftc"', script)
        self.assertIn('readlink "$swiftc_path"', script)
        self.assertIn("clang_compile_exit", script)
        self.assertIn("XCODEBRIDGE_CLANG_EXECUTION_OK", script)
        self.assertIn('clang_target="$developer_dir/usr/bin/clang"', script)
        self.assertNotIn("xcrun --find swiftc", script)
        self.assertNotIn("xcrun_find_swiftc_begin", script)
        self.assertNotIn("xcrun --version", script)

    def test_missing_swiftc_is_reported_not_claimed_as_success(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/' + tool if tool == 'clang' else 'MISSING'}\n"
            for tool in TOOLS
        )
        result = parse_observation(output)
        self.assertEqual(result["status"], "swiftc_not_installed")
        self.assertTrue(result["discovery_complete"])
        self.assertIsNone(result["tools"]["swiftc"])
        self.assertFalse(result["swiftc_success_token_seen"])

    def test_swift_compile_and_execution_requires_both_zero_exit_codes(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/swiftc' if tool == 'swiftc' else 'MISSING'}\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|swiftc_version_begin\n"
            "Apple Swift version test\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_version_end\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_compile_exit|0\n"
            "XCODEBRIDGE_SWIFT_EXECUTION_OK\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_run_exit|0\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["status"], "swiftc_compile_and_run_passed")
        self.assertEqual(result["swiftc_compile_exit_code"], 0)
        self.assertEqual(result["swiftc_run_exit_code"], 0)
        self.assertTrue(result["swiftc_success_token_seen"])
        self.assertIn("Apple Swift version", result["swiftc_version"])

    def test_compile_failure_is_not_a_pass(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/swiftc' if tool == 'swiftc' else 'MISSING'}\n"
            for tool in TOOLS
        )
        output += "XCODEBRIDGE_TOOLCHAIN|swiftc_compile_exit|1\n"
        result = parse_observation(output)
        self.assertEqual(result["status"], "swiftc_compile_failed")



    def test_compiler_loader_failure_is_not_misreported_as_compile_error(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/Library/Developer/DarlingCLT/usr/bin/swiftc' if tool == 'swiftc' else 'MISSING'}\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|swiftc_path_diagnostics_begin\n"
            "resolved_path=/Library/Developer/DarlingCLT/usr/bin/swiftc\n"
            "exists=yes\n"
            "executable=yes\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_path_diagnostics_end\n"
            "Executing /Library/Developer/DarlingCLT/usr/bin/swiftc\n"
            "Failed to execute program\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_compile_exit|1\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["status"], "swiftc_launch_failed")
        self.assertIn("exists=yes", result["swiftc_path_diagnostics"])
        self.assertFalse(result["swiftc_success_token_seen"])

    def test_missing_selected_swift_toolchain_is_not_misreported_as_loader_failure(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/swiftc' if tool == 'swiftc' else 'MISSING'}\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|swiftc_target_diagnostics_begin\n"
            "selected_developer_dir=/Library/Developer/DarlingCLT/\n"
            "selected_swiftc_target=/Library/Developer/DarlingCLT/usr/bin/swiftc\n"
            "swiftc_target_exists=no\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_target_diagnostics_end\n"
            "Failed to execute program /Library/Developer/DarlingCLT/usr/bin/swiftc\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_compile_exit|1\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["status"], "swiftc_toolchain_missing")
        self.assertFalse(result["swiftc_target_exists"])
        self.assertIn("swiftc_target_exists=no", result["swiftc_target_diagnostics"])

    def test_missing_selected_toolchain_is_an_informational_ci_result(self):
        with (
            patch.object(probe_darling_toolchain.shutil, "which", return_value="/usr/bin/darling"),
            patch.object(
                probe_darling_toolchain,
                "run_probe",
                return_value={"status": "swiftc_toolchain_missing"},
            ),
            redirect_stdout(StringIO()),
        ):
            self.assertEqual(probe_darling_toolchain.main([]), 0)

    def test_swift_run_requires_success_token(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/swiftc' if tool == 'swiftc' else 'MISSING'}\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|swiftc_compile_exit|0\n"
            "XCODEBRIDGE_TOOLCHAIN|swiftc_run_exit|0\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["status"], "swiftc_output_unconfirmed")

    def test_timeout_preserves_partial_tool_inventory(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|MISSING\n"
            for tool in TOOLS[:2]
        )

        def fake_runner(*args, **kwargs):
            raise subprocess.TimeoutExpired(args[0], kwargs["timeout"], output=output)

        result = run_probe("darling", runner=fake_runner)
        self.assertTrue(result["timed_out"])
        self.assertFalse(result["discovery_complete"])
        self.assertEqual(result["status"], "incomplete")

    def test_clang_missing_selected_target_is_reported_as_unavailable(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/clang' if tool == 'clang' else 'MISSING'}\\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_begin\\n"
            "clang_target_exists=no\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_end\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_version_begin\\n"
            "Failed to execute program /Library/Developer/DarlingCLT/usr/bin/clang\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_version_end\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_compile_exit|1\\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["clang_status"], "clang_toolchain_missing")
        self.assertFalse(result["clang_target_exists"])
        self.assertFalse(result["clang_success_token_seen"])

    def test_clang_compile_and_execution_requires_zero_exit_codes_and_token(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/clang' if tool == 'clang' else 'MISSING'}\\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_begin\\n"
            "clang_target_exists=yes\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_end\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_version_begin\\n"
            "clang version test\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_version_end\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_compile_exit|0\\n"
            "XCODEBRIDGE_CLANG_EXECUTION_OK\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_run_exit|0\\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["clang_status"], "clang_compile_and_run_passed")
        self.assertEqual(result["clang_compile_exit_code"], 0)
        self.assertEqual(result["clang_run_exit_code"], 0)
        self.assertTrue(result["clang_success_token_seen"])
        self.assertIn("clang version test", result["clang_version"])

    def test_clang_compile_failure_is_not_a_pass(self):
        output = "".join(
            f"XCODEBRIDGE_TOOLCHAIN|tool|{tool}|"
            f"{'/usr/bin/clang' if tool == 'clang' else 'MISSING'}\\n"
            for tool in TOOLS
        )
        output += (
            "XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_begin\\n"
            "clang_target_exists=yes\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_path_diagnostics_end\\n"
            "XCODEBRIDGE_TOOLCHAIN|clang_compile_exit|1\\n"
        )
        result = parse_observation(output)
        self.assertEqual(result["clang_status"], "clang_compile_failed")

    def test_clang_compile_failure_fails_ci_even_if_swift_toolchain_is_missing(self):
        with (
            patch.object(probe_darling_toolchain.shutil, "which", return_value="/usr/bin/darling"),
            patch.object(
                probe_darling_toolchain,
                "run_probe",
                return_value={
                    "status": "swiftc_toolchain_missing",
                    "clang_status": "clang_compile_failed",
                },
            ),
            redirect_stdout(StringIO()),
        ):
            self.assertEqual(probe_darling_toolchain.main([]), 1)

if __name__ == "__main__":
    unittest.main()
