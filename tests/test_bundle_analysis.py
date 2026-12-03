import struct
import tempfile
import unittest
from pathlib import Path

from xcodebridge.bundle_analysis import analyze_bundle


def macho_image(dependencies=(), install_name=None):
    commands = []
    values = ([(0xD, install_name)] if install_name else []) + [
        (0xC, dependency) for dependency in dependencies
    ]
    for command_id, value in values:
        encoded = value.encode("utf-8") + b"\0"
        command_size = (24 + len(encoded) + 3) & ~3
        commands.append(
            struct.pack("<IIIIII", command_id, command_size, 24, 0, 0, 0)
            + encoded + b"\0" * (command_size - 24 - len(encoded))
        )
    command_bytes = b"".join(commands)
    return (
        struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 6,
                    len(commands), len(command_bytes), 0, 0)
        + command_bytes
    )


class BundleAnalysisTests(unittest.TestCase):
    def test_discovers_and_analyzes_bundle_macho_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            app = root / "Contents" / "Developer" / "Applications" / "Tool.app" / "Tool"
            library = root / "Contents" / "Frameworks" / "libExample.dylib"
            app.parent.mkdir(parents=True)
            library.parent.mkdir(parents=True)
            app.write_bytes(macho_image(["@rpath/libExample.dylib"]))
            library.write_bytes(macho_image(install_name="@rpath/libExample.dylib"))
            report = analyze_bundle(root)

        self.assertEqual(report["status"], "complete")
        self.assertEqual(report["summary"]["macho_files_discovered"], 2)
        self.assertEqual(report["summary"]["images_parsed"], 2)
        self.assertEqual(report["dependency_analysis"]["dependencies"][0]["resolution"], "resolved_exact")

    def test_oversized_binary_is_skipped_and_report_is_partial(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            binary = root / "Contents" / "Tool"
            binary.parent.mkdir(parents=True)
            binary.write_bytes(macho_image() + b"x" * 20)
            report = analyze_bundle(root, max_file_size=16)
        self.assertEqual(report["status"], "partial")
        self.assertEqual(report["summary"]["macho_files_skipped"], 1)
        self.assertEqual(report["skipped_files"][0]["status"], "size_limit_exceeded")

    def test_macho_file_limit_is_reported_as_partial(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            folder = root / "Contents"
            folder.mkdir(parents=True)
            for name in ("A", "B"):
                (folder / name).write_bytes(macho_image())
            report = analyze_bundle(root, max_macho_files=1)
        self.assertEqual(report["status"], "partial")
        self.assertIn("max_macho_files_reached", report["summary"]["truncated_reasons"])
        self.assertEqual(report["summary"]["macho_files_selected"], 1)

    def test_rejects_invalid_limits(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            with self.assertRaisesRegex(ValueError, "max_macho_files"):
                analyze_bundle(root, max_macho_files=0)
            with self.assertRaisesRegex(ValueError, "max_file_size"):
                analyze_bundle(root, max_file_size=0)


if __name__ == "__main__":
    unittest.main()
