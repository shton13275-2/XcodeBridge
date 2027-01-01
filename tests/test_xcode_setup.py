import hashlib
import plistlib
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch, Mock
from types import SimpleNamespace

from xcodebridge import xcode_setup as setup


def thin(cpu=setup.CPU_X86_64, filetype=2):
    return struct.pack("<8I", 0xfeedfacf, cpu, 3, filetype, 0, 0, 0, 0)


def bundle(root, name="Xcode.app", version="26.6", binary=None):
    app = root / name
    entry = app / "Contents/MacOS/Xcode"
    entry.parent.mkdir(parents=True)
    entry.write_bytes(thin() if binary is None else binary)
    (app / "Contents/Info.plist").write_bytes(plistlib.dumps({
        "CFBundleIdentifier": "com.apple.dt.Xcode", "CFBundleExecutable": "Xcode",
        "CFBundleShortVersionString": version}))
    return app


class XcodeSetupTests(unittest.TestCase):
    def test_bundle_and_architecture(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            self.assertTrue(setup.inspect_bundle(bundle(root))["x86_64"])
            for i, raw in enumerate((thin(0x100000c), thin(filetype=6), b"bad")):
                with self.assertRaisesRegex(ValueError, "x86_64"):
                    setup.inspect_bundle(bundle(root, f"Xcode{i}.app", binary=raw))
            fat = struct.pack(">7I", 0xcafebabe, 1, setup.CPU_X86_64, 3, 32, 32, 0)
            fat += b"\0" * 4 + thin()
            self.assertTrue(setup.inspect_bundle(bundle(root, "XcodeFat.app", binary=fat))["x86_64"])
            with self.assertRaises(ValueError):
                setup.inspect_bundle(bundle(root, "XcodeBadFat.app",
                                            binary=fat[:-32] + thin(0x100000c)))

    def test_discovery_does_not_guess_version(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            one = bundle(root)
            bundle(root, "Xcode-Beta.app", "27.0")
            with self.assertRaisesRegex(ValueError, "multiple"):
                setup.discover([root])
            self.assertEqual(setup.discover([root], "26.6")["bundle"], str(one))
            self.assertIsNone(setup.discover([root], "99"))

    def test_archive_digest_and_magic(self):
        with tempfile.TemporaryDirectory() as d:
            archive = Path(d) / "Xcode.xip"
            raw = b"xar!synthetic"
            archive.write_bytes(raw)
            setup.verify_archive(archive, hashlib.sha256(raw).hexdigest())
            with self.assertRaisesRegex(ValueError, "mismatch"):
                setup.verify_archive(archive, "1" * 64)
            with self.assertRaisesRegex(ValueError, "SHA-256"):
                setup.verify_archive(archive, None)
            archive.write_bytes(b"<html>")
            with self.assertRaisesRegex(ValueError, "not an XIP"):
                setup.verify_archive(archive, "1" * 64)

    def test_official_url_and_redirect(self):
        setup.apple_url("https://download.developer.apple.com/path/Xcode.xip")
        for url in ("http://download.developer.apple.com/path",
                    "https://download.developer.apple.com.evil.test/",
                    "https://user:password@developer.apple.com/",
                    "https://developer.apple.com:8000/"):
            with self.assertRaises(ValueError):
                setup.apple_url(url)
        with self.assertRaises(ValueError):
            setup.AppleRedirect().redirect_request(None, None, 302, "", {},
                                                   "https://example.com/file")

    def test_preparation_cli_has_no_implicit_execution(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            app = bundle(root)
            out = root / "report.json"
            self.assertEqual(setup.main(["--bundle", str(app), "--output", str(out)]), 0)
            import json
            report = json.loads(out.read_text())
            self.assertEqual(report["status"], "prepared")
            self.assertFalse(report["launch_attempted"])
            self.assertFalse(report["runtime_verified"])
            self.assertFalse(report["bundle"]["signature_verified"])

    def test_extraction_stages_and_does_not_replace(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            archive = root / "Xcode.xip"
            archive.write_bytes(b"xar!synthetic")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            def fake_expand(command, cwd, check):
                self.assertEqual(command[:2], ["/usr/bin/xip", "--expand"])
                bundle(cwd)
            with patch.object(setup.sys, "platform", "darwin"), patch.object(
                    setup.subprocess, "run", side_effect=fake_expand):
                with self.assertRaisesRegex(ValueError, "compatible"):
                    setup.extract_archive(archive, root, digest, version="99")
                self.assertFalse((root / "Xcode.app").exists())
                info = setup.extract_archive(archive, root, digest, version="26.6")
                self.assertEqual(info["version"], "26.6")
                with self.assertRaisesRegex(ValueError, "already exists"):
                    setup.extract_archive(archive, root, digest)
                self.assertFalse(list(root.glob(".xcode-stage-*")))

    def test_launch_attempt_does_not_claim_xcode_execution(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            app = bundle(root)
            darling = root / "darling"
            darling.write_text("synthetic")
            darling.chmod(0o700)
            out = root / "report.json"
            mock_launch = Mock(return_value={"status": "timeout"})
            with patch.dict("sys.modules", {"xcodebridge.app_launch":
                            SimpleNamespace(launch=mock_launch)}), patch.object(
                            setup.sys, "platform", "linux"), patch.object(
                            setup.os, "geteuid", return_value=1000), patch.dict(
                            "os.environ", {"GITHUB_ACTIONS": "false"}):
                self.assertEqual(setup.main(["--bundle", str(app), "--darling", str(darling),
                                             "--execute", "--output", str(out)]), 1)
            import json
            report = json.loads(out.read_text())
            self.assertTrue(report["launch_attempted"])
            self.assertFalse(report["xcode_executed"])
            self.assertFalse(report["runtime_verified"])
            mock_launch.assert_called_once_with(str(app), darling, 30, entry_only=True,
                                                    bundle_developer_dir=True, probe_toolchain=True)

    def test_ci_disallows_archive_preparation_and_execution(self):
        with tempfile.TemporaryDirectory() as d, patch.dict("os.environ", {"GITHUB_ACTIONS": "true"}):
            root = Path(d)
            out = root / "report.json"
            self.assertEqual(setup.main(["--archive", str(root / "missing.xip"),
                                         "--output", str(out)]), 1)
            self.assertIn("local-only", out.read_text())
            self.assertEqual(setup.main(["--bundle", str(bundle(root)), "--execute",
                                         "--output", str(out)]), 1)
            self.assertIn("local-only", out.read_text())


if __name__ == "__main__":
    unittest.main()
