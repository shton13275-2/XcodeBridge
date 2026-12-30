"""Verify the XB16 bundle, its local framework and editor acceptance criteria."""
import ctypes
import hashlib
import importlib.util
from pathlib import Path
import plistlib
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent


def load(path):
    spec = importlib.util.spec_from_file_location(Path(path).stem, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


package = load("xb16/package.py")
verify = load("xb11/verify_results.py")


class EditorTests(unittest.TestCase):
    def test_only_verified_completion_is_packaged(self):
        source = package.SOURCE.read_bytes()
        report = {"status": "passed", "source_sha256": hashlib.sha256(source).hexdigest(),
                  "completed_member": "xb15Member"}
        with tempfile.TemporaryDirectory() as tmp:
            contents = Path(tmp)
            self.assertTrue(package.resources(contents, report))
            info = plistlib.loads((contents / "Info.plist").read_bytes())
            self.assertEqual(info["CFBundleExecutable"], "XB16Editor")
            resources = contents / "Resources"
            draft = (resources / "Draft.swift").read_bytes()
            member = resources / "Completion.txt"
            self.assertEqual(member.read_bytes(), b"xb15Member")
            self.assertEqual(draft.replace(b"sample.", b"sample." + member.read_bytes()), source)
            self.assertEqual((resources / "Expected.swift").read_bytes(), source)
            for bad in (dict(report, status="failed"), dict(report, source_sha256="wrong"),
                        dict(report, completed_member="different"), {}):
                self.assertFalse(package.resources(contents, bad))
                self.assertEqual(member.read_bytes(), b"")

    def test_local_dependency_must_resolve_to_the_framework(self):
        edge = {"source_image": "Contents/MacOS/XB16Editor",
                "dependency": "@rpath/XB16Kit.framework/XB16Kit",
                "target_image": "Contents/Frameworks/XB16Kit.framework/XB16Kit",
                "resolution": "resolved_exact"}
        report = {"summary": {"images_parsed": 2}, "status": "complete",
                  "framework_dependency_inventory": {"references": [edge]}}
        self.assertEqual(package.check_dependency(report), edge)
        for key, value in [("source_image", "other"), ("resolution", "requires_rpath_expansion"),
                           ("target_image", None), ("dependency", "@rpath/wrong")]:
            report["framework_dependency_inventory"]["references"] = [dict(edge, **{key: value})]
            with self.assertRaises(ValueError):
                package.check_dependency(report)

    @unittest.skipUnless(shutil.which("cc"), "no host C compiler")
    def test_framework_accepts_only_one_exact_insertion_after_dot(self):
        with tempfile.TemporaryDirectory() as tmp:
            library = Path(tmp) / "kit.so"
            subprocess.run(["cc", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
                            ROOT / "xb16/kit.c", "-o", library], check=True)
            offset = ctypes.CDLL(str(library)).xb16_insertion
            offset.argtypes = [ctypes.c_char_p] * 3
            offset.restype = ctypes.c_long
            source = package.SOURCE.read_bytes()
            draft = source.replace(b"sample.xb15Member", b"sample.")
            self.assertEqual(offset(draft, b"xb15Member", source), draft.index(b"sample.") + 7)
            for args in [(draft, b"", source), (draft, b"wrong", source), (draft, b"xb15Member", source[:-1]),
                         (b"a", b"b", b"ab"), (b"", b"name", b"name"), (b"a.", b"b", b"a.")]:
                self.assertEqual(offset(*args), -1)

    def test_editor_requires_visible_window_and_ordered_markers(self):
        report = {"status": "passed", "marker_and_exit_passed": True, "exit_code": 0,
                  "timed_out": False, "x11": {"viewable": True},
                  "stdout": "XB16_BUNDLE_OK\nXB16_EDIT_OK\nXB16_EDITOR_OK\n"}
        self.assertTrue(verify.passed("xb16", report))
        for bad in (dict(report, x11={"viewable": False}), dict(report, exit_code=4),
                    dict(report, timed_out=True), dict(report, stdout="XB16_EDITOR_OK\n"),
                    dict(report, stdout="XB16_EDIT_OK\nXB16_BUNDLE_OK\nXB16_EDITOR_OK\n")):
            self.assertFalse(verify.passed("xb16", bad))
