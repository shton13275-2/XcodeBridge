import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent / "xb11"


def load(name):
    spec = importlib.util.spec_from_file_location(Path(name).stem, ROOT / name)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


ir = load("cross/convert_ir.py")
nightly = load("run_nightly.py")
verify = load("verify_results.py")
SAMPLE = '''target triple = "x86_64-unknown-linux-gnu"
@_swift1_autolink_entries = private constant [0 x i8] zeroinitializer, section ".swift1_autolink_entries"
@entry = private constant i32 0, section "swift5_entry"
define i32 @main() { ret i32 0 }
'''


class CrossTests(unittest.TestCase):
    def test_preserve_function_and_map_sections(self):
        output = ir.convert(SAMPLE)
        self.assertIn('section "__TEXT,__swift5_entry"', output)
        self.assertIn('section "__TEXT,__xb_autolink"', output)
        self.assertEqual(output.splitlines()[-1], SAMPLE.splitlines()[-1])

    def test_reject_unexpected_ir(self):
        for old, new in (("x86_64", "aarch64"), ("swift5_entry", "other"),
                         ("[0 x i8]", "[1 x i8]"), ("@main", "@missing")):
            with self.subTest(old=old), self.assertRaises(ValueError):
                ir.convert(SAMPLE.replace(old, new))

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
