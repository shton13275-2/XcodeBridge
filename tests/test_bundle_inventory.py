import tempfile
import unittest
from pathlib import Path

from xcodebridge.bundle_inventory import inventory_bundle


class BundleInventoryTests(unittest.TestCase):
    def test_classifies_bundle_types_and_macho_magic(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            contents = root / "Contents"
            framework = contents / "Frameworks" / "Sample.framework"
            framework.mkdir(parents=True)
            (framework / "Sample").write_bytes(b"\xcf\xfa\xed\xfe" + b"\0" * 32)
            (contents / "Info.plist").write_text("<plist/>", encoding="utf-8")
            service = contents / "XPCServices" / "Sample.xpc"
            service.mkdir(parents=True)
            (service / "Info.plist").write_text("<plist/>", encoding="utf-8")

            report = inventory_bundle(root)
            kinds = {item["path"]: item["kind"] for item in report["entries"]}
            self.assertEqual(report["status"], "complete")
            self.assertEqual(kinds["Contents/Frameworks/Sample.framework"], "framework_bundle")
            self.assertEqual(
                kinds["Contents/Frameworks/Sample.framework/Sample"], "macho_binary"
            )
            self.assertEqual(kinds["Contents/Info.plist"], "property_list")
            self.assertEqual(kinds["Contents/XPCServices/Sample.xpc"], "xpc_service_bundle")

    def test_does_not_follow_symlinks(self):
        with tempfile.TemporaryDirectory() as temporary:
            base = Path(temporary)
            root = base / "Xcode.app"
            outside = base / "outside"
            root.mkdir()
            outside.mkdir()
            (outside / "secret.bin").write_bytes(b"data")
            link = root / "external"
            try:
                link.symlink_to(outside, target_is_directory=True)
            except (OSError, NotImplementedError):
                self.skipTest("symlinks are unavailable on this runner")

            report = inventory_bundle(root)
            kinds = {item["path"]: item["kind"] for item in report["entries"]}
            self.assertEqual(kinds["external"], "symlink_skipped")
            self.assertNotIn("external/secret.bin", kinds)

    def test_reports_entry_limit_as_partial(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for index in range(5):
                (root / f"file-{index}.txt").write_text("x", encoding="utf-8")
            report = inventory_bundle(root, max_entries=2)
            self.assertEqual(report["status"], "partial")
            self.assertIn("max_entries_reached", report["summary"]["truncated_reasons"])
            self.assertEqual(report["summary"]["entries_recorded"], 2)

    def test_rejects_invalid_limits_and_non_directory(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            with self.assertRaisesRegex(ValueError, "max_entries"):
                inventory_bundle(root, max_entries=0)
            file_path = root / "not-a-directory"
            file_path.write_text("x", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "not a directory"):
                inventory_bundle(file_path)


if __name__ == "__main__":
    unittest.main()
