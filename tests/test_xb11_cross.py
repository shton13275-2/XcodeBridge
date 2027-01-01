import importlib.util
import hashlib
import json
import subprocess
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent / "xb11"


def load(name):
    spec = importlib.util.spec_from_file_location(Path(name).stem, ROOT / name)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


interfaces = load("cross/interfaces.py")
nightly = load("run_nightly.py")
verify = load("verify_results.py")


class CrossTests(unittest.TestCase):
    def test_interfaces_are_pinned(self):
        pin = json.loads(interfaces.PIN.read_text())
        self.assertEqual(set(pin["modules"]), interfaces.MODULES)
        for digest in pin["modules"].values():
            self.assertRegex(digest, r"^[0-9a-f]{64}$")
        pin["modules"]["../untrusted"] = "0" * 64
        with self.assertRaises(ValueError):
            interfaces.fetch(Path("."), pin, runner=None)

    def test_bad_hash_does_not_write_interface(self):
        def download(argv, **kwargs):
            return subprocess.CompletedProcess(argv, 0, b"changed contents")
        with tempfile.TemporaryDirectory() as d:
            pin = json.loads(interfaces.PIN.read_text())
            with self.assertRaisesRegex(ValueError, "checksum"):
                interfaces.fetch(Path(d), pin, download)
            self.assertFalse(list(Path(d).iterdir()))

    def test_verified_interfaces_are_scoped(self):
        def download(argv, **kwargs):
            self.assertIn("darlinghq/darling-swift/" + pin["commit"], argv[-1])
            return subprocess.CompletedProcess(argv, 0, b"test module")
        pin = json.loads(interfaces.PIN.read_text())
        pin["modules"] = dict.fromkeys(interfaces.MODULES, hashlib.sha256(b"test module").hexdigest())
        with tempfile.TemporaryDirectory() as d:
            interfaces.fetch(Path(d), pin, download)
            self.assertEqual(len(list(Path(d).glob("*.swiftmodule/*.swiftinterface"))), len(interfaces.MODULES))

    def test_inventory_does_not_follow_symlink_directories(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d) / "guest"
            root.mkdir()
            (root / "swiftc").touch()
            (root / "M.swiftinterface").touch()
            (root / "loop").symlink_to(root)
            self.assertEqual(nightly.inventory(root), {"tools": ["/swiftc"], "swift_module_files": 1})

    def test_unmapped_window_fails(self):
        result = {"status": "passed", "marker_and_exit_passed": True, "x11": {"viewable": False}}
        self.assertFalse(verify.passed("appkit", result))
        result["x11"]["viewable"] = True
        self.assertTrue(verify.passed("appkit", result))

    def test_guest_must_pass_independently(self):
        result = {"status": "passed", "compiler": {"status": "launch_failed"},
                  "fixtures": {k: {"status": "passed"} for k in ("basic", "foundation")}}
        self.assertFalse(verify.passed("guest", result))
        result["compiler"]["status"] = "passed"
        self.assertTrue(verify.passed("guest", result))
        result["fixtures"]["foundation"]["status"] = "blocked_compiler"
        self.assertFalse(verify.passed("guest", result))
