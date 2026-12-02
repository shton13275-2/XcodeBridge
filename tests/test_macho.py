import struct
import unittest

from xcodebridge.macho import MachOParseError, parse_macho


def thin64(commands=b"", ncmds=0, cpu_type=0x01000007, cpu_subtype=3):
    header = struct.pack("<IiiIIIII", 0xFEEDFACF, cpu_type, cpu_subtype, 2, ncmds, len(commands), 0, 0)
    return header + commands


class MachOParserTests(unittest.TestCase):
    def test_minimal_64_bit_image(self):
        parsed = parse_macho(thin64())
        self.assertEqual(parsed.format, "thin")
        self.assertEqual(parsed.slices[0].image.format, "Mach-O 64-bit")
        self.assertEqual(parsed.slices[0].image.endian, "little")
        self.assertEqual(parsed.slices[0].image.file_type_name, "MH_EXECUTE")

    def test_dylib_dependency(self):
        path = b"/usr/lib/libSystem.B.dylib\0"
        command_size = 24 + len(path)
        command = struct.pack("<IIIIII", 0xC, command_size, 24, 0, 0, 0) + path
        parsed = parse_macho(thin64(command, 1))
        self.assertEqual(parsed.slices[0].image.dylibs, ["/usr/lib/libSystem.B.dylib"])
        self.assertEqual(parsed.slices[0].image.commands[0].name, "LC_LOAD_DYLIB")

    def test_bad_load_command_size_is_rejected(self):
        command = struct.pack("<II", 0x1B, 4)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1))

    def test_command_area_mismatch_is_rejected(self):
        command = struct.pack("<II", 0x1B, 8)
        data = thin64(command, 1)[:-1]
        with self.assertRaises(MachOParseError):
            parse_macho(data)

    def test_fat32_image(self):
        inner = thin64()
        table_end = 8 + 20
        fat_header = struct.pack(">II", 0xCAFEBABE, 1)
        arch = struct.pack(">iiIII", 0x01000007, 3, table_end, len(inner), 0)
        parsed = parse_macho(fat_header + arch + inner)
        self.assertEqual(parsed.format, "fat32")
        self.assertEqual(len(parsed.slices), 1)
        self.assertEqual(parsed.slices[0].image.format, "Mach-O 64-bit")

    def test_fat_metadata_mismatch_is_rejected(self):
        inner = thin64()
        table_end = 28
        fat_header = struct.pack(">II", 0xCAFEBABE, 1)
        arch = struct.pack(">iiIII", 12, 0, table_end, len(inner), 0)
        with self.assertRaises(MachOParseError):
            parse_macho(fat_header + arch + inner)

    def test_minimal_32_bit_big_endian_image(self):
        header = struct.pack(">IiiIIII", 0xFEEDFACE, 7, 3, 2, 0, 0, 0)
        parsed = parse_macho(header)
        image = parsed.slices[0].image
        self.assertEqual(image.format, "Mach-O 32-bit")
        self.assertEqual(image.endian, "big")

    def test_fat64_image(self):
        inner = thin64()
        table_end = 8 + 32
        fat_header = struct.pack(">II", 0xCAFEBABF, 1)
        arch = struct.pack(">iiQQII", 0x01000007, 3, table_end, len(inner), 0, 0)
        parsed = parse_macho(fat_header + arch + inner)
        self.assertEqual(parsed.format, "fat64")
        self.assertEqual(len(parsed.slices), 1)

    def test_invalid_dylib_name_offset_is_rejected(self):
        path = b"/usr/lib/libSystem.B.dylib\\0"
        command_size = 24 + len(path)
        command = struct.pack("<IIIIII", 0xC, command_size, 8, 0, 0, 0) + path
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1))

    def test_invalid_rpath_offset_is_rejected(self):
        command = struct.pack("<III", 0x8000001C, 13, 8) + b"\\0"
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1))

    def test_unknown_file_is_rejected(self):
        with self.assertRaises(MachOParseError):
            parse_macho(b"not a Mach-O file")


if __name__ == "__main__":
    unittest.main()
