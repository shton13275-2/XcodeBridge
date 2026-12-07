import struct
import sys
import tempfile
import unittest
from pathlib import Path

from xcodebridge.chained_file_analysis import analyze_chained_fixup_file
from xcodebridge.macho import MachOParseError

sys.path.insert(0, str(Path(__file__).parent / "xb9"))
from generate_macho_chained_file_fixture import build_fixture


class ChainedFileAnalysisTests(unittest.TestCase):
    def test_analyzes_a_macho_file_read_from_disk(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "sample.macho"
            path.write_bytes(build_fixture())

            report = analyze_chained_fixup_file(path)

        self.assertEqual(report["mode"], "read_only_file_chained_fixup_analysis")
        self.assertEqual(report["source"]["format"], "thin")
        self.assertEqual(report["source"]["slice_count"], 1)
        self.assertEqual(report["summary"]["chained_fixup_commands"], 1)
        self.assertEqual(report["summary"]["fixup_entries"], 1)
        self.assertEqual(report["summary"]["ready_count"], 1)
        self.assertEqual(report["summary"]["invalid_count"], 0)
        self.assertEqual(report["summary"]["unsupported_count"], 0)
        self.assertEqual(report["summary"]["unresolved_count"], 0)

        entry = report["slices"][0]["analysis"]["entries"][0]
        self.assertEqual(entry["kind"], "rebase")
        self.assertEqual(entry["status"], "rebase_metadata_ready")
        self.assertEqual(entry["location"]["file_offset"], 0x110)
        self.assertEqual(entry["location"]["image_relative_vm_offset"], 0x110)
        self.assertEqual(entry["rebase_target"]["image_relative_vm_offset"], 0x123)
        self.assertFalse(report["execution_boundary"]["macho_code_executed"])
        self.assertFalse(report["execution_boundary"]["fixups_applied"])
        self.assertFalse(report["execution_boundary"]["memory_modified"])

    def test_file_without_chained_fixups_returns_an_empty_analysis(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "plain.macho"
            path.write_bytes(build_fixture(include_chained_fixups=False))
            report = analyze_chained_fixup_file(path)

        self.assertEqual(report["summary"]["chained_fixup_commands"], 0)
        self.assertEqual(report["summary"]["fixup_entries"], 0)
        self.assertEqual(report["summary"]["ready_count"], 0)
        self.assertEqual(report["slices"][0]["analysis"]["entries"], [])

    def test_file_size_limit_is_enforced_before_parsing(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "oversized.macho"
            path.write_bytes(build_fixture())
            with self.assertRaises(MachOParseError):
                analyze_chained_fixup_file(path, max_file_size=64)

    def test_non_macho_file_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "not-macho.bin"
            path.write_bytes(b"not a Mach-O file")
            with self.assertRaises(MachOParseError):
                analyze_chained_fixup_file(path)

    def test_fat_file_analyzes_each_architecture_slice(self):
        thin = build_fixture()
        slice_offset = 0x1000
        fat_header = struct.pack(">II", 0xCAFEBABF, 1)
        architecture = struct.pack(
            ">iiQQII",
            0x0100000C,
            0,
            slice_offset,
            len(thin),
            12,
            0,
        )
        fat_data = fat_header + architecture
        fat_data += bytes(slice_offset - len(fat_data)) + thin

        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "universal.macho"
            path.write_bytes(fat_data)
            report = analyze_chained_fixup_file(path)

        self.assertEqual(report["source"]["format"], "fat64")
        self.assertEqual(report["source"]["slice_count"], 1)
        self.assertEqual(report["summary"]["architecture_slices"], 1)
        self.assertEqual(report["summary"]["fixup_entries"], 1)
        self.assertEqual(report["slices"][0]["architecture"]["cpu_type"], 0x0100000C)


if __name__ == "__main__":
    unittest.main()
