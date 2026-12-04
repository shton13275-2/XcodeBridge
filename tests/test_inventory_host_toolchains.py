import tempfile
import unittest
from pathlib import Path

from scripts import inventory_host_toolchains as inventory


class HostToolchainInventoryTests(unittest.TestCase):
    def test_records_discovered_commands_and_version_output(self):
        def fake_which(name):
            return f"/tools/{name}" if name in {"clang", "swiftc", "ld64.lld"} else None

        def fake_runner(args, **kwargs):
            return type("Result", (), {"returncode": 0, "stdout": "tool version", "stderr": ""})()

        report = inventory.inventory_host(
            which=fake_which,
            runner=fake_runner,
            env={},
            system="Linux",
        )
        self.assertEqual(report["commands"]["clang"]["path"], "/tools/clang")
        self.assertEqual(report["commands"]["clang"]["version_probe"]["output"], "tool version")
        self.assertTrue(report["commands"]["swiftc"]["available"])
        self.assertTrue(report["commands"]["ld64.lld"]["available"])
        self.assertFalse(report["commands"]["gcc"]["available"])
        self.assertTrue(report["read_only"])

    def test_records_windows_sdk_environment_and_candidate_paths(self):
        with tempfile.TemporaryDirectory() as temporary:
            sdk = Path(temporary) / "Windows Kits" / "10" / "Include"
            sdk.mkdir(parents=True)
            report = inventory.inventory_host(
                which=lambda _name: None,
                env={"WindowsSdkDir": str(sdk), "WindowsSDKVersion": "10.0.test"},
                system="Windows",
            )
        self.assertEqual(report["sdk_environment"]["WindowsSDKVersion"], "10.0.test")
        found = {item["path"]: item for item in report["sdk_path_candidates"]}
        self.assertTrue(found[str(sdk)]["exists"])

    def test_windows_defaults_include_standard_sdk_roots(self):
        report = inventory.inventory_host(
            which=lambda _name: None,
            env={},
            system="Windows",
        )
        paths = {item["path"] for item in report["sdk_path_candidates"]}
        self.assertIn("C:/Program Files (x86)/Windows Kits/10/Include", paths)
        self.assertIn("C:/Program Files (x86)/Windows Kits/10/Lib", paths)

    def test_version_probe_timeout_is_reported(self):
        def timeout_runner(*_args, **_kwargs):
            raise inventory.subprocess.TimeoutExpired("clang", 8)

        result = inventory._run_version("/tools/clang", ["--version"], timeout_runner)
        self.assertTrue(result["timed_out"])
        self.assertIsNone(result["exit_code"])

    def test_empty_environment_does_not_invent_sdk_paths(self):
        report = inventory.inventory_host(
            which=lambda _name: None,
            env={},
            system="Unknown",
        )
        self.assertEqual(report["sdk_environment"], {})
        self.assertEqual(report["sdk_path_candidates"], [])
        self.assertTrue(all(not item["available"] for item in report["commands"].values()))


if __name__ == "__main__":
    unittest.main()
