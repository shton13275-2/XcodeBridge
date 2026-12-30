import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from xcodebridge.app_launch import launch


class AppLaunchTests(unittest.TestCase):
    def test_launch_outcomes(self):
        with tempfile.TemporaryDirectory(prefix="app with spaces ") as directory:
            bundle = Path(directory)
            report = {"entry": "Contents/MacOS/Test", "inventory": {"parse_errors": []}}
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
