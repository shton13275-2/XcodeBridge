import struct
import tempfile
import unittest
from pathlib import Path

from xcodebridge.dependencies import analyze_files


def dylib_image(install_name=None, dependencies=(), cpu_type=0x01000007, cpu_subtype=3):
    commands = []
    for command_id, value in [(0xD, install_name)] + [(0xC, item) for item in dependencies]:
        if value is None:
            continue
        encoded = value.encode("utf-8") + b"\0"
        commands.append(struct.pack("<IIIIII", command_id, 24 + len(encoded), 24, 0, 0, 0) + encoded)
    command_bytes = b"".join(commands)
    header = struct.pack(
        "<IiiIIIII", 0xFEEDFACF, cpu_type, cpu_subtype, 6, len(commands),
        len(command_bytes), 0, 0
    )
    return header + command_bytes


class StaticDependencyAnalysisTests(unittest.TestCase):
    def test_exact_install_name_match_creates_resolved_edge(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            app = root / "App"
            library = root / "libB.dylib"
            app.write_bytes(dylib_image(dependencies=["@rpath/libB.dylib"]))
            library.write_bytes(dylib_image(install_name="@rpath/libB.dylib"))

            report = analyze_files([app, library])

        self.assertEqual(report["analysis_mode"], "static_metadata_only")
        self.assertEqual(len(report["images"]), 2)
        self.assertEqual(report["dependencies"][0]["resolution"], "resolved_exact")
        self.assertEqual(report["dependencies"][0]["target"], report["images"][1]["id"])

    def test_system_dependency_is_classified_without_file_access(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / "App"
            binary.write_bytes(dylib_image(dependencies=["/usr/lib/libSystem.B.dylib"]))
            report = analyze_files([binary])

        edge = report["dependencies"][0]
        self.assertEqual(edge["resolution"], "system_dependency")
        self.assertIsNone(edge["target"])

    def test_rpath_basename_match_is_only_a_candidate(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "App"
            library = Path(directory) / "libB.dylib"
            app.write_bytes(dylib_image(dependencies=["@rpath/libB.dylib"]))
            library.write_bytes(dylib_image(install_name="/private/lib/libB.dylib"))
            report = analyze_files([app, library])

        self.assertEqual(report["dependencies"][0]["resolution"], "candidate_only")
        self.assertIsNone(report["dependencies"][0]["target"])

    def test_parse_errors_are_reported_per_file(self):
        with tempfile.TemporaryDirectory() as directory:
            bad = Path(directory) / "bad.bin"
            bad.write_bytes(b"not a Mach-O")
            report = analyze_files([bad])

        self.assertEqual(report["files"][0]["status"], "error")
        self.assertEqual(report["images"], [])
        self.assertEqual(report["dependencies"], [])

    def test_empty_input_is_rejected(self):
        with self.assertRaises(ValueError):
            analyze_files([])


if __name__ == "__main__":
    unittest.main()
