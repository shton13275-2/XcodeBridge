import plistlib
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from xcodebridge.app_launch import launch, guest_command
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

    def test_bundle_toolchain_is_explicit_and_failure_does_not_block_launch(self):
        with tempfile.TemporaryDirectory(prefix="app with spaces '") as directory:
            app = Path(directory)
            developer = app / "Contents/Developer"
            developer.mkdir(parents=True)
            report = {"entry": "Contents/MacOS/Test", "inventory": {"parse_errors": []},
                      "entry_x86_64_executable": True}
            guest = "/Volumes/SystemRoot" + str(developer)
            import shlex
            with patch("xcodebridge.app_launch.preflight", return_value=report), patch(
                    "xcodebridge.app_launch.subprocess.run", side_effect=[
                        subprocess.CompletedProcess([], 1, b"", b"xcrun: developer path invalid"),
                        subprocess.CompletedProcess([], 0, b"APPKIT_OK", b"")]) as run:
                result = launch(app, "darling", 30, entry_only=True,
                                bundle_developer_dir=True, probe_toolchain=True)
                self.assertEqual(result["status"], "exited")
                self.assertEqual(result["guest_toolchain"]["status"], "failed")
                self.assertEqual(result["guest_developer_dir"], guest)
                self.assertEqual(run.call_args_list[0].args[0], guest_command(
                    "darling", "/usr/bin/xcrun", guest, ("--find", "swiftc")))
                self.assertIn("export DEVELOPER_DIR=" + shlex.quote(guest) + "; ",
                              run.call_args_list[1].args[0][-1])
                self.assertFalse(result["runtime_verified"])

    def test_comparison_distinguishes_fallback_and_sanitizes(self):
        from xcodebridge.app_launch import compare_guest_toolchains, toolchain_comparison_summary
        developer = "/Volumes/SystemRoot/Example Xcode.app/Contents/Developer"
        def runner(command, **kwargs):
            import shlex
            args = shlex.split(command[-1])
            if "--find" in args:
                # Even an exit-zero result is not attributed to the selected provider
                # when the returned executable is outside it.
                return subprocess.CompletedProcess([], 0, b"/usr/bin/swiftc\n", b"raw path")
            return subprocess.CompletedProcess([], 1, b"", b"not installed")
        with patch("xcodebridge.app_launch.subprocess.run", side_effect=runner) as run:
            routes = compare_guest_toolchains("darling", developer)
        self.assertEqual(set(routes), {"xcode", "apple_clt", "darling_clt"})
        self.assertFalse(routes["xcode"]["shim"]["swiftc"]["inside_selected_developer"])
        self.assertFalse(routes["xcode"]["direct_present"])
        self.assertFalse(any(call.kwargs["timeout"] > 5 for call in run.call_args_list))
        summary = toolchain_comparison_summary(routes)
        self.assertNotIn("raw path", str(summary))
        self.assertNotIn(developer, str(summary))
        self.assertEqual(summary["xcode"]["shim"]["swiftc"]["exit_code"], 0)

    def test_developer_dir_must_not_escape_bundle(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            app = root / "Probe.app"
            (app / "Contents").mkdir(parents=True)
            (app / "Contents/Developer").symlink_to(root, target_is_directory=True)
            report = {"entry": "Contents/MacOS/Test", "inventory": {"parse_errors": []},
                      "entry_x86_64_executable": True}
            with patch("xcodebridge.app_launch.preflight", return_value=report), patch(
                    "xcodebridge.app_launch.subprocess.run") as run:
                self.assertEqual(launch(app, "darling", 30, bundle_developer_dir=True)["status"],
                                 "preflight_failed")
                run.assert_not_called()


class LoaderDiagnosticTests(unittest.TestCase):
    def test_bounded_loader_lines(self):
        from xcodebridge.app_launch import diagnostic_lines
        lines = diagnostic_lines("unrelated output\nSymbol not found: _example\nReferenced from: /Volumes/SystemRoot/home/xb16ci/xb17.ABC/Xcode.app\nExpected in: /usr/lib/libExample.dylib")
        self.assertEqual(lines, ["Symbol not found: _example", "Referenced from: <stage>/Xcode.app", "Expected in: /usr/lib/libExample.dylib"])
        self.assertEqual(len(diagnostic_lines("Symbol not found: _x\n" * 40)), 24)

    def test_vimage_abort_is_distinct_from_missing_loader_symbol(self):
        from xcodebridge.app_launch import diagnostic_lines
        msg = "vImage: vImageDecodeVectorHalf is not implemented"
        with tempfile.TemporaryDirectory() as directory:
            report = {"entry": "Contents/MacOS/Test", "inventory": {"parse_errors": []},
                      "entry_x86_64_executable": True}
            with patch("xcodebridge.app_launch.preflight", return_value=report), patch(
                    "xcodebridge.app_launch.subprocess.run", return_value=subprocess.CompletedProcess(
                        [], 134, b"", msg.encode())):
                result = launch(directory, "darling", 30)
        self.assertEqual(result["diagnostic"], "reported_vimage_unimplemented")
        self.assertFalse(result["runtime_verified"])
        self.assertEqual(diagnostic_lines(msg), [msg])
