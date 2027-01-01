import importlib.util
import json
import os
from pathlib import Path
import tempfile
import subprocess
from types import SimpleNamespace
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
            "schema": 2, "stock_sha256": self.expected,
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


    def test_sudo_deny_only_listing(self):
        heading = b"User xb16ci may run the following commands on runner:\n"
        self.assertEqual(m.sudo_policy_status(0, heading + b"    (ALL : ALL) !ALL\n"),
                         "deny_all_listing")
        for rules in (b"(ALL : ALL) ALL\n(ALL : ALL) !ALL", b"(ALL) NOPASSWD: !ALL",
                      b"(ALL) !/usr/bin/id", b"(ALL) !ALL\n(root) /usr/bin/id"):
            self.assertEqual(m.sudo_policy_status(0, heading + rules), "not_denied")
        self.assertNotEqual(m.sudo_policy_status(1, b"User xb16ci is not allowed to run sudo on runner.\n(root) ALL"),
                            "explicit_denial")

    def test_guard_checks_effective_command_policy(self):
        policy = subprocess.CompletedProcess([], 0,
            b"User xb16ci may run the following commands on runner:\n    (ALL : ALL) !ALL\n", b"")
        env = {"GITHUB_ACTIONS": "true", "RUNNER_ENVIRONMENT": "github-hosted",
               "XB17_DISPOSABLE_PROVIDER_TEST": "1"}
        with patch.dict(m.os.environ, env), patch.object(m.os, "geteuid", return_value=0), \
             patch.object(m.os.path, "lexists", return_value=False), \
             patch("pwd.getpwnam", return_value=SimpleNamespace(pw_uid=1234, pw_gid=1234)), \
             patch.object(m.os, "getgrouplist", return_value=[1234]):
            for code, err in ((0, b""), (1, b"sudo: a password is required"), (2, b"")):
                with patch.object(m.subprocess, "run", side_effect=[
                    policy, subprocess.CompletedProcess([], code, b"", err)]):
                    with self.assertRaises(ValueError):
                        m.guard({})
            report = {}
            with patch.object(m.subprocess, "run", side_effect=[
                policy, subprocess.CompletedProcess([], 1, b"", b"")]) as run:
                m.guard(report)
            self.assertEqual(report["sudo_id_policy"], "denied")
            self.assertEqual(run.call_args.args[0], ["sudo", "-n", "-l", "-U", "xb16ci", "/usr/bin/id"])

    def test_dynamic_probe_requires_all_numerical_markers(self):
        markers = b"DSYEV PASS dsyev:\nDSYEV PASS dsyev_:\nDSYEV PASS dsyev$NEWLAPACK:\n"
        with patch.object(m.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, markers, b"")):
            report = {}
            m.dynamic_probe(report)
            self.assertEqual(report["dynamic_provider_probe"], "passed")
        with patch.object(m.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, b"DSYEV PASS dsyev:", b"")):
            with self.assertRaises(ValueError):
                m.dynamic_probe({})

    def test_actual_overlay_also_compares_compiler_routes(self):
        bundle = self.root / "Xcode.app"
        (self.root / "launch.json").touch()
        (self.root / "launch.json").unlink()
        def invoke(args, **kwargs):
            (self.root / "launch.json").touch()
            self.assertIn("--compare-toolchains", args)
            self.assertIn("--bundle-developer-dir", args)
            self.assertGreater(kwargs["timeout"], 200)
            return subprocess.CompletedProcess(args, 1, b"", b"")
        with patch.object(m.subprocess, "run", side_effect=invoke):
            report = {}
            m.launch(bundle, report)
            self.assertTrue(report["actual_launch_attempted"])
            self.assertEqual(report["launcher_exit"], 1)


    def test_both_providers_rollback_on_combined_failure(self):
        math = self.root / "libsystem_m.dylib"
        alias = self.root / "xb17math.dylib"
        math.write_bytes(m.MAGIC + b"math-original")
        expected = m.digest(math.read_bytes())
        math_report, acc_report = {}, {}
        with self.assertRaisesRegex(RuntimeError, "combined failure"):
            with m.activated(math, alias, expected, self.files, math_report):
                with m.activated(self.stock, self.alias, self.expected, self.files, acc_report):
                    raise RuntimeError("combined failure")
        self.assertEqual(m.digest(math.read_bytes()), expected)
        self.assertEqual(m.digest(self.stock.read_bytes()), self.expected)
        self.assertTrue(math_report["provider_restored"])
        self.assertTrue(acc_report["provider_restored"])
        self.assertFalse(alias.exists())
        self.assertFalse(self.alias.exists())
