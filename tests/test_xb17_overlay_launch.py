import importlib.util
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("overlay", Path(__file__).resolve().parents[1] / "scripts/xb17_overlay_launch.py")
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


@unittest.skipUnless(hasattr(os, 'O_NOFOLLOW'), 'POSIX overlay file operations')
class OverlayTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.stock = self.root / "Accelerate"
        self.alias = self.root / "XB17Stock"
        self.original = m.MAGIC + b"original"
        self.stock.write_bytes(self.original)
        self.files = {n: m.MAGIC + n.encode() for n in m.NAMES}
        self.expected = m.digest(self.original)

    def test_activate_and_restore_on_failure(self):
        report = {}
        with self.assertRaisesRegex(RuntimeError, "consumer failed"):
            with m.activated(self.stock, self.alias, self.expected, self.files, report):
                self.assertEqual(self.stock.read_bytes(), self.files["overlay.dylib"])
                self.assertEqual(self.alias.read_bytes(), self.files["stock-alias.dylib"])
                raise RuntimeError("consumer failed")
        self.assertEqual(self.stock.read_bytes(), self.original)
        self.assertFalse(self.alias.exists())
        self.assertTrue(report["provider_restored"])

    def test_rollback_when_wrapper_install_fails(self):
        report = {}
        real_write = m.write_new
        def fail_wrapper(path, data):
            if path == self.stock:
                raise OSError("install failed")
            real_write(path, data)
        with patch.object(m, "write_new", side_effect=fail_wrapper):
            with self.assertRaises(OSError):
                with m.activated(self.stock, self.alias, self.expected, self.files, report):
                    self.fail()
        self.assertEqual(self.stock.read_bytes(), self.original)
        self.assertTrue(report["provider_restored"])
        self.assertFalse(self.alias.exists())

    def test_refuse_stale_and_wrong_digest(self):
        self.alias.write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "stale"):
            with m.activated(self.stock, self.alias, self.expected, self.files, {}):
                self.fail()
        self.assertEqual(self.alias.read_bytes(), b"stale")
        self.alias.unlink()
        with self.assertRaisesRegex(ValueError, "digest"):
            with m.activated(self.stock, self.alias, "0" * 64, self.files, {}):
                self.fail()
        self.assertEqual(self.stock.read_bytes(), self.original)

    def test_prepared_hashes_and_no_symlink(self):
        for n, data in self.files.items():
            (self.root / n).write_bytes(data)
        (self.root / "manifest.json").write_text(json.dumps({
            "schema": 1, "stock_sha256": self.expected,
            "files": {n: m.digest(d) for n, d in self.files.items()}}))
        self.assertEqual(m.load_prepared(self.root), (self.expected, self.files))
        p = self.root / m.NAMES[0]
        p.write_bytes(m.MAGIC + b"tamper")
        with self.assertRaisesRegex(ValueError, "hash"):
            m.load_prepared(self.root)
        p.unlink()
        p.symlink_to(self.stock)
        with self.assertRaises(OSError):
            m.load_prepared(self.root)

    def test_child_environment_is_explicit(self):
        with patch.dict(m.os.environ, {"XB17_TRANSFER_KEY": "secret", "GITHUB_TOKEN": "secret"}):
            cmd = m.user_command("true")
        self.assertIn("-i", cmd)
        self.assertNotIn("secret", " ".join(cmd))
        self.assertEqual(cmd[:4], ["runuser", "-u", "xb16ci", "--"])

    def test_sudo_policy_requires_a_named_denial_not_just_failure(self):
        for denial in (
            b"User xb16ci is not allowed to run sudo on runner.\n",
            b"sudo-rs: Sorry, user xb16ci may not run sudo on runner.\n",
            b"xb16ci is not in the sudoers file.\n",
            b"xb16ci is not in the sudoers file. This incident will be reported.\n",
        ):
            self.assertEqual(m.sudo_policy_status(1, denial), "explicit_denial")
            self.assertEqual(m.sudo_policy_status(0, denial), "not_denied")
        for failure in (
            b"sudo: a password is required",
            b"sudo: invalid argument",
            b"root is not allowed to run sudo on runner.",
            b"User xb16ci may run the following commands on runner:",
            b"User xb16ci is not allowed to run sudo on runner.\nNOPASSWD: ALL",
        ):
            self.assertNotEqual(m.sudo_policy_status(1, failure), "explicit_denial")
