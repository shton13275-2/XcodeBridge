import subprocess
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
from urllib.error import HTTPError

from scripts import xb18_native_reference as ref


class NativeReferenceTests(unittest.TestCase):
    def test_archive_probe_reads_only_magic(self):
        response = Mock(status=206)
        response.geturl.return_value = ref.UNIVERSAL_URL
        response.read.return_value = b"xar!"
        opener = Mock()
        opener.open.return_value.__enter__ = Mock(return_value=response)
        opener.open.return_value.__exit__ = Mock(return_value=False)
        with patch.object(ref, "build_opener", return_value=opener):
            result = ref.probe_archive_endpoint()
        response.read.assert_called_once_with(4)
        request = opener.open.call_args.args[0]
        self.assertEqual(request.get_header("Range"), "bytes=0-3")
        self.assertEqual(result["status"], "xar_header_observed")
        self.assertFalse(result["full_archive_verified"])

    def test_auth_failure_and_rejected_hosts(self):
        opener = Mock()
        opener.open.side_effect = HTTPError(ref.UNIVERSAL_URL, 403, "Forbidden", {}, None)
        with patch.object(ref, "build_opener", return_value=opener):
            result = ref.probe_archive_endpoint()
        self.assertEqual(result["http_status"], 403)
        self.assertEqual(ref.probe_archive_endpoint("https://example.com/file")["status"],
                         "url_or_redirect_rejected")

    def test_native_process_exit_is_not_a_window(self):
        proc = Mock()
        proc.wait.return_value = 0
        proc.poll.return_value = 0
        proc.returncode = 0
        with patch.object(ref.subprocess, "Popen", return_value=proc):
            result = ref.observe_native(Path("/Xcode.app/Contents/MacOS/Xcode"),
                                        Path("/Xcode.app/Contents/Developer"))
        self.assertTrue(result["process_started"])
        self.assertEqual(result["status"], "exited_during_observation")
        self.assertFalse(result["window_verified"])
        proc.terminate.assert_not_called()

    def test_process_survival_is_bounded_and_terminated(self):
        proc = Mock()
        proc.wait.side_effect = [subprocess.TimeoutExpired([], 12), 0]
        proc.poll.return_value = None
        proc.returncode = 0
        with patch.object(ref.subprocess, "Popen", return_value=proc):
            result = ref.observe_native(Path("/Xcode.app/Contents/MacOS/Xcode"),
                                        Path("/Xcode.app/Contents/Developer"))
        self.assertEqual(result["status"], "running_at_deadline")
        self.assertFalse(result["window_verified"])
        proc.terminate.assert_called_once()

    def test_toolchain_lookup_distinguishes_selected_bundle(self):
        bundle = Path("/Applications/Xcode.app")
        developer = bundle / "Contents/Developer"
        responses = [
            subprocess.CompletedProcess([], 0, str(developer / "usr/bin/swiftc") + "\n", ""),
            subprocess.CompletedProcess([], 1, "", "not found"),
            subprocess.CompletedProcess([], 0, "/usr/bin/xcrun\n", ""),
        ]
        with patch.object(ref.subprocess, "run", side_effect=responses) as run:
            result = ref.native_toolchain(bundle, developer)
        self.assertTrue(result["swiftc"]["inside_bundle"])
        self.assertEqual(result["xcodebuild"]["status"], "not_found")
        self.assertFalse(result["xcrun"]["inside_bundle"])
        self.assertEqual(run.call_args_list[0].kwargs["env"]["DEVELOPER_DIR"], str(developer))


    def test_missing_clt_is_not_tested_as_installed(self):
        developer = Path("/Applications/Xcode.app/Contents/Developer")
        with patch.object(Path, "is_dir", return_value=False), patch.object(ref.subprocess, "run") as run:
            result = ref.native_clt_comparison(developer)
        self.assertFalse(result["apple_clt"]["present"])
        self.assertEqual(result["apple_clt"]["tools"], {})
        run.assert_not_called()
