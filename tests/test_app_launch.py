import plistlib
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from xcodebridge.app_launch import launch
from xcodebridge.app_preflight import preflight


class AppLaunchTests(unittest.TestCase):
    def test_launch_outcomes(self):
        with tempfile.TemporaryDirectory(prefix="app with spaces ") as directory:
            bundle = Path(directory)
            report = {"entry": "Contents/MacOS/Test", "inventory": {"parse_errors": []},
                      "entry_x86_64_executable": True}
            with patch("xcodebridge.app_launch.preflight", return_value=report):
                with patch("xcodebridge.app_launch.subprocess.run", return_value=subprocess.CompletedProcess([], 139, b"", b"dyld error")) as run:
                    result = launch(bundle, "/opt/darling/bin/darling", 30)
                    self.assertEqual(result["exit_code"], 139)
                    self.assertEqual(result["stderr"], "dyld error")
                    self.assertFalse(result["runtime_verified"])
                    self.assertEqual(run.call_args.args[0][1:4], ["shell", "/bin/sh", "-c"])
                    import shlex
                    self.assertEqual(shlex.split(run.call_args.args[0][4]),
                                     ["exec", "/Volumes/SystemRoot" + str(bundle / report["entry"])])
                with patch("xcodebridge.app_launch.subprocess.run", side_effect=subprocess.TimeoutExpired([], 30, output=b"started")):
                    self.assertEqual(launch(bundle, "darling", 30)["status"], "timeout")
                with patch("xcodebridge.app_launch.subprocess.run", side_effect=FileNotFoundError()):
                    self.assertEqual(launch(bundle, "darling", 30)["status"], "launcher_error")

    def test_entry_only_ignores_unrelated_malformed_image(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "Probe.app"
            executable = app / "Contents/MacOS/Test"
            executable.parent.mkdir(parents=True)
            (app / "Contents/Info.plist").write_bytes(plistlib.dumps({"CFBundleExecutable": "Test"}))
            executable.write_bytes(struct.pack("<8I", 0xfeedfacf, 0x1000007, 3, 2, 0, 0, 0, 0))
            malformed = app / "Contents/Other"
            malformed.write_bytes(bytes.fromhex("cffaedfe"))
            self.assertEqual(preflight(app)["binary_count"], 2)
            self.assertTrue(preflight(app)["inventory"]["parse_errors"])
            result = preflight(app, entry_only=True)
            self.assertEqual(result["binary_count"], 1)
            self.assertEqual(result["scope"], "entry_only")
            self.assertTrue(result["entry_x86_64_executable"])
            self.assertFalse(result["inventory"]["parse_errors"])
            with patch("xcodebridge.app_launch.subprocess.run", return_value=subprocess.CompletedProcess(
                    [], 1, b"", b"dyld: Library not loaded: test")) as run:
                self.assertEqual(launch(app, "darling", 30)["status"], "preflight_failed")
                run.assert_not_called()
                result = launch(app, "darling", 30, entry_only=True)
                self.assertEqual(result["diagnostic"], "reported_missing_library")
                self.assertFalse(result["runtime_verified"])
                run.assert_called_once()
            executable.write_bytes(struct.pack("<8I", 0xfeedfacf, 0x100000c, 0, 2, 0, 0, 0, 0))
            with patch("xcodebridge.app_launch.subprocess.run") as run:
                self.assertEqual(launch(app, "darling", 30, entry_only=True)["status"], "preflight_failed")
                run.assert_not_called()

    def test_invalid_bundle_reports_preflight_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            with patch("xcodebridge.app_launch.subprocess.run") as run:
                self.assertEqual(launch(Path(directory), "darling", 30)["status"], "preflight_failed")
                run.assert_not_called()
