import hashlib
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent / "xb9"))
from generate_minimal_macho_fixture import (
    CPU_TYPE_ARM64,
    CPU_TYPE_X86_64,
    ENTRY_OFFSET,
    FILE_SIZE,
    LC_MAIN,
    LC_SEGMENT_64,
    build_fixture,
    write_fixtures,
)


class MinimalMachOFixtureTests(unittest.TestCase):
    def test_valid_fixture_has_one_text_segment_and_lc_main(self):
        data = build_fixture()
        self.assertEqual(len(data), FILE_SIZE)
        magic, cpu_type, _, file_type, ncmds, sizeofcmds, _, _ = struct.unpack_from(
            "<IiiIIIII", data, 0
        )
        self.assertEqual(magic, 0xFEEDFACF)
        self.assertEqual(cpu_type, CPU_TYPE_X86_64)
        self.assertEqual(file_type, 2)
        self.assertEqual(ncmds, 2)
        self.assertEqual(sizeofcmds, 96)
        segment_cmd, segment_size = struct.unpack_from("<II", data, 32)
        self.assertEqual(segment_cmd, LC_SEGMENT_64)
        self.assertEqual(segment_size, 72)
        segment = struct.unpack_from("<II16sQQQQiiII", data, 32)
        self.assertEqual(segment[2].rstrip(b"\\0"), b"__TEXT")
        self.assertEqual(segment[7], 5)
        self.assertEqual(segment[8], 5)
        entry_cmd, entry_size, entry_offset, stack_size = struct.unpack_from(
            "<IIQQ", data, 104
        )
        self.assertEqual(entry_cmd, LC_MAIN)
        self.assertEqual(entry_size, 24)
        self.assertEqual(entry_offset, ENTRY_OFFSET)
        self.assertEqual(stack_size, 0)
        self.assertEqual(data[ENTRY_OFFSET : ENTRY_OFFSET + 6], bytes.fromhex("B82A000000C3"))

    def test_wrong_architecture_fixture_changes_cpu_type(self):
        data = build_fixture(cpu_type=CPU_TYPE_ARM64)
        self.assertEqual(struct.unpack_from("<i", data, 4)[0], CPU_TYPE_ARM64)

    def test_out_of_range_entry_fixture_is_malformed(self):
        data = build_fixture(entry_offset=0x3000)
        self.assertEqual(struct.unpack_from("<Q", data, 112)[0], 0x3000)

    def test_writer_emits_manifest_and_sha256(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            manifest = write_fixtures(output)
            for name, record in manifest["cases"].items():
                data = (output / record["file"]).read_bytes()
                self.assertEqual(len(data), FILE_SIZE)
                self.assertEqual(hashlib.sha256(data).hexdigest(), record["sha256"])
            self.assertTrue((output / "fixture-manifest.json").is_file())


if __name__ == "__main__":
    unittest.main()
