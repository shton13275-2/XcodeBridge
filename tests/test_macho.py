import struct
import unittest

from xcodebridge.macho import MachOParseError, _build_chained_import_binding_hints, _decode_chained_ptr_64, _decode_chained_ptr_arm64e, _decode_chained_ptr_arm64e_shared_cache, _parse_export_trie, parse_file, parse_macho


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
        command_size = (24 + len(path) + 3) & ~3
        command = struct.pack("<IIIIII", 0xC, command_size, 24, 0, 0, 0) + path + b"\0" * (command_size - 24 - len(path))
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

    def test_symbol_table_is_parsed(self):
        symbol_offset = 56
        string_offset = symbol_offset + 16
        strings = b"\0_test_symbol\0"
        command = struct.pack("<IIIIII", 0x2, 24, symbol_offset, 1, string_offset, len(strings))
        symbol = struct.pack("<IBBHQ", 1, 0x0F, 1, 0, 0x1234)
        parsed = parse_macho(thin64(command, 1) + symbol + strings)
        self.assertEqual(len(parsed.slices[0].image.symbols), 1)
        self.assertEqual(parsed.slices[0].image.symbols[0].name, "_test_symbol")
        self.assertEqual(parsed.slices[0].image.symbols[0].value, 0x1234)

    def test_invalid_symbol_string_index_is_rejected(self):
        symbol_offset = 56
        string_offset = symbol_offset + 16
        strings = b"\\0x\\0"
        command = struct.pack("<IIIIII", 0x2, 24, symbol_offset, 1, string_offset, len(strings))
        symbol = struct.pack("<IBBHQ", 99, 0x0F, 1, 0, 0x1234)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + symbol + strings)

    def test_64_bit_section_metadata_is_parsed(self):
        section = struct.pack("<16s16sQQIIIIIIII", b"__text", b"__TEXT", 0x1000, 4, 184, 2, 0, 0, 0x80000400, 0, 0, 0)
        segment_header = struct.pack("<II16sQQQQIIII", 0x19, 152, b"__TEXT", 0x1000, 4, 184, 4, 7, 5, 1, 0)
        command = segment_header + section
        parsed = parse_macho(thin64(command, 1) + b"CODE")
        parsed_section = parsed.slices[0].image.segments[0].sections[0]
        self.assertEqual(parsed_section.name, "__text")
        self.assertEqual(parsed_section.segment_name, "__TEXT")
        self.assertEqual(parsed_section.file_offset, 184)

    def test_section_range_outside_containing_segment_is_rejected(self):
        section = struct.pack("<16s16sQQIIIIIIII", b"__text", b"__TEXT", 0x1000, 4, 188, 2, 0, 0, 0x80000400, 0, 0, 0)
        segment_header = struct.pack("<II16sQQQQIIII", 0x19, 152, b"__TEXT", 0x1000, 8, 184, 4, 7, 5, 1, 0)
        command = segment_header + section
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + b"CODEMORE")

    def test_fat_slices_must_not_overlap(self):
        inner = thin64()
        table_end = 8 + 2 * 20
        fat_header = struct.pack(">II", 0xCAFEBABE, 2)
        arch = struct.pack(">iiIII", 0x01000007, 3, table_end, len(inner), 0)
        with self.assertRaises(MachOParseError):
            parse_macho(fat_header + arch + arch + inner)

    def test_load_command_size_must_be_four_byte_aligned(self):
        command = struct.pack("<II", 0x1B, 9) + b"x"
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1))

    def test_fat_alignment_exponent_is_bounded(self):
        inner = thin64()
        table_end = 28
        fat_header = struct.pack(">II", 0xCAFEBABE, 1)
        arch = struct.pack(">iiIII", 0x01000007, 3, table_end, len(inner), 32)
        with self.assertRaises(MachOParseError):
            parse_macho(fat_header + arch + inner)

    def test_fat_slice_offset_must_match_declared_alignment(self):
        inner = thin64()
        table_end = 28
        fat_header = struct.pack(">II", 0xCAFEBABE, 1)
        arch = struct.pack(">iiIII", 0x01000007, 3, table_end, len(inner), 3)
        with self.assertRaises(MachOParseError):
            parse_macho(fat_header + arch + inner)

    def test_empty_fat_slice_is_rejected(self):
        table_end = 28
        fat_header = struct.pack(">II", 0xCAFEBABE, 1)
        arch = struct.pack(">iiIII", 0x01000007, 3, table_end, 0, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(fat_header + arch)

    def test_fat64_reserved_field_must_be_zero(self):
        inner = thin64()
        table_end = 40
        fat_header = struct.pack(">II", 0xCAFEBABF, 1)
        arch = struct.pack(">iiQQII", 0x01000007, 3, table_end, len(inner), 0, 1)
        with self.assertRaises(MachOParseError):
            parse_macho(fat_header + arch + inner)

    def test_section_virtual_range_must_fit_segment(self):
        section = struct.pack("<16s16sQQIIIIIIII", b"__text", b"__TEXT", 0x1004, 1, 184, 2, 0, 0, 0x80000400, 0, 0, 0)
        segment_header = struct.pack("<II16sQQQQIIII", 0x19, 152, b"__TEXT", 0x1000, 4, 184, 4, 7, 5, 1, 0)
        command = segment_header + section
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + b"CODE")

    def test_section_alignment_exponent_is_bounded(self):
        section = struct.pack("<16s16sQQIIIIIIII", b"__text", b"__TEXT", 0x1000, 4, 184, 32, 0, 0, 0x80000400, 0, 0, 0)
        segment_header = struct.pack("<II16sQQQQIIII", 0x19, 152, b"__TEXT", 0x1000, 4, 184, 4, 7, 5, 1, 0)
        command = segment_header + section
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + b"CODE")

    def test_parser_limits_are_validated(self):
        with self.assertRaises(ValueError):
            parse_macho(thin64(), max_commands=-1)
        with self.assertRaises(ValueError):
            parse_macho(thin64(), max_architectures=0)

    def test_32_bit_section_metadata_is_parsed(self):
        section = struct.pack("<16s16sIIIIIIIII", b"__text", b"__TEXT", 0x1000, 4, 152, 2, 0, 0, 0x80000400, 0, 0)
        segment_header = struct.pack("<II16sIIIIIIII", 0x1, 124, b"__TEXT", 0x1000, 4, 152, 4, 7, 5, 1, 0)
        command = segment_header + section
        header = struct.pack("<IiiIIII", 0xFEEDFACE, 7, 3, 2, 1, len(command), 0)
        parsed = parse_macho(header + command + b"CODE")
        parsed_section = parsed.slices[0].image.segments[0].sections[0]
        self.assertEqual(parsed_section.name, "__text")
        self.assertEqual(parsed_section.address, 0x1000)

    def test_duplicate_symbol_table_commands_are_rejected(self):
        command = struct.pack("<IIIIII", 0x2, 24, 56, 0, 56, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command + command, 2))

    def test_parse_file_rejects_invalid_size_limit(self):
        with self.assertRaises(ValueError):
            parse_file("path-does-not-need-to-exist", max_file_size=-1)
        with self.assertRaises(ValueError):
            parse_file("path-does-not-need-to-exist", max_file_size=True)

    def test_dyld_info_stream_ranges_are_inventoried(self):
        command = struct.pack("<12I", 0x22, 48, 80, 4, 0, 0, 0, 0, 0, 0, 0, 0)
        parsed = parse_macho(thin64(command, 1) + b"REBA")
        details = parsed.slices[0].image.commands[0].details
        self.assertEqual(details["streams"]["rebase"]["offset"], 80)
        self.assertEqual(details["streams"]["rebase"]["size"], 4)
        self.assertEqual(details["streams"]["bind"]["size"], 0)

    def test_dyld_info_stream_out_of_bounds_is_rejected(self):
        command = struct.pack("<12I", 0x80000022, 48, 0xFFFFFFF0, 32, 0, 0, 0, 0, 0, 0, 0, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1))

    def test_chained_fixups_header_is_inventoried(self):
        command = struct.pack("<IIII", 0x80000034, 16, 48, 32)
        payload = struct.pack("<7I", 0, 28, 28, 28, 0, 1, 0) + bytes(4)
        parsed = parse_macho(thin64(command, 1) + payload)
        details = parsed.slices[0].image.commands[0].details["chained_fixups"]
        self.assertEqual(details["version"], 0)
        self.assertEqual(details["imports_count"], 0)

    def test_chained_fixups_import_table_bounds_are_enforced(self):
        command = struct.pack("<IIII", 0x80000034, 16, 48, 32)
        payload = struct.pack("<7I", 0, 28, 28, 28, 2, 3, 0) + b"DATA"
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + payload)

    def test_section_relocation_table_range_is_validated(self):
        section = struct.pack("<16s16sQQIIIIIIII", b"__text", b"__TEXT", 0x1000, 4, 184, 2, 188, 1, 0x80000400, 0, 0, 0)
        segment_header = struct.pack("<II16sQQQQIIII", 0x19, 152, b"__TEXT", 0x1000, 4, 184, 4, 7, 5, 1, 0)
        parsed = parse_macho(thin64(segment_header + section, 1) + b"CODE" + b"RELOCATE")
        parsed_section = parsed.slices[0].image.segments[0].sections[0]
        self.assertEqual(parsed_section.relocation_offset, 188)
        self.assertEqual(parsed_section.relocation_count, 1)

    def test_section_relocation_table_out_of_bounds_is_rejected(self):
        section = struct.pack("<16s16sQQIIIIIIII", b"__text", b"__TEXT", 0x1000, 4, 184, 2, 0xFFFFFFF0, 2, 0x80000400, 0, 0, 0)
        segment_header = struct.pack("<II16sQQQQIIII", 0x19, 152, b"__TEXT", 0x1000, 4, 184, 4, 7, 5, 1, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(segment_header + section, 1) + b"CODE")

    def test_rebase_stream_opcodes_are_decoded(self):
        stream = bytes([0x21, 0x05, 0x31, 0x03, 0x70, 0x02, 0x00])
        command = struct.pack("<12I", 0x22, 48, 80, len(stream), 0, 0, 0, 0, 0, 0, 0, 0)
        parsed = parse_macho(thin64(command, 1) + stream)
        ops = parsed.slices[0].image.commands[0].details["streams"]["rebase"]["operations"]
        self.assertEqual([op["opcode"] for op in ops], [
            "SET_SEGMENT_AND_OFFSET_ULEB", "ADD_ADDR_ULEB",
            "DO_REBASE_ADD_ADDR_ULEB", "DONE"
        ])
        self.assertEqual(ops[0]["value"], 5)
        self.assertEqual(ops[2]["value"], 2)

    def test_bind_stream_decodes_symbol_and_addend(self):
        stream = bytes([0x40]) + b"_example_symbol\0" + bytes([0x60, 0x7F, 0x90, 0x00])
        command = struct.pack("<12I", 0x22, 48, 80 + len(stream), 0, 80, len(stream), 0, 0, 0, 0, 0, 0)
        parsed = parse_macho(thin64(command, 1) + stream)
        ops = parsed.slices[0].image.commands[0].details["streams"]["bind"]["operations"]
        self.assertEqual(ops[0]["symbol"], "_example_symbol")
        self.assertEqual(ops[1]["addend"], -1)
        self.assertEqual(ops[2]["opcode"], "DO_BIND")

    def test_dyld_stream_rejects_truncated_leb128(self):
        stream = bytes([0x21, 0x80])
        command = struct.pack("<12I", 0x22, 48, 80, len(stream), 0, 0, 0, 0, 0, 0, 0, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + stream)

    def test_dyld_stream_rejects_unknown_opcode(self):
        stream = bytes([0xF0])
        command = struct.pack("<12I", 0x22, 48, 80, len(stream), 0, 0, 0, 0, 0, 0, 0, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + stream)

    def test_dyld_stream_rejects_overflowing_leb128(self):
        stream = bytes([0x21]) + bytes([0xFF] * 9) + bytes([0x02])
        command = struct.pack("<12I", 0x22, 48, 80, len(stream), 0, 0, 0, 0, 0, 0, 0, 0)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + stream)


    def _chained_fixups_command(self, pointer_format=9, segment_relative=8, segment_size=24, page_count=1):
        payload = bytearray(struct.pack("<7I", 0, 28, 64, 65, 0, 1, 0))
        payload += struct.pack("<II", 1, segment_relative)
        payload += struct.pack("<IHHQIH", segment_size, 4096, pointer_format, 0, 0, page_count)
        payload += struct.pack("<H", 0xFFFF)
        payload += bytes(68 - len(payload))
        command = struct.pack("<IIII", 0x80000034, 16, 80, len(payload))
        return thin64(command, 1) + bytes(80 - 48) + payload

    def test_chained_fixups_starts_in_image_and_segment_are_inventoried(self):
        parsed = parse_macho(self._chained_fixups_command())
        details = parsed.slices[0].image.commands[0].details["chained_fixups"]
        self.assertEqual(len(details["segments"]), 1)
        segment = details["segments"][0]
        self.assertEqual(segment["pointer_format_name"], "DYLD_CHAINED_PTR_ARM64E_USERLAND")
        self.assertTrue(segment["pointer_format_supported"])
        self.assertEqual(segment["page_size"], 4096)
        self.assertEqual(segment["page_starts"], [0xFFFF])

    def test_chained_fixups_rejects_segment_offset_outside_payload(self):
        with self.assertRaises(MachOParseError):
            parse_macho(self._chained_fixups_command(segment_relative=0xFFFFFFF0))

    def test_chained_fixups_rejects_truncated_page_start_array(self):
        with self.assertRaises(MachOParseError):
            parse_macho(self._chained_fixups_command(segment_size=23, page_count=1))

    def test_chained_fixups_preserves_unknown_pointer_format_as_unsupported(self):
        parsed = parse_macho(self._chained_fixups_command(pointer_format=0x7FFF))
        segment = parsed.slices[0].image.commands[0].details["chained_fixups"]["segments"][0]
        self.assertIsNone(segment["pointer_format_name"])
        self.assertFalse(segment["pointer_format_supported"])



    def _chained_imports_command(self, imports_format=1, symbols_format=0, bad_name_offset=False):
        entry_sizes = {1: 4, 2: 8, 3: 16}
        entry_size = entry_sizes[imports_format]
        name_offset = (0x7FFFFF if imports_format in {1, 2} else 0xFFFFFFFF) if bad_name_offset else 1
        if imports_format == 1:
            packed = (name_offset << 9) | (1 << 8) | 0xFF
            entry = struct.pack("<I", packed)
        elif imports_format == 2:
            packed = (name_offset << 9) | (1 << 8) | 0xFE
            entry = struct.pack("<Ii", packed, -7)
        else:
            packed = (name_offset << 32) | (0x1234 << 17) | (1 << 16) | 0xFFFF
            entry = struct.pack("<Qq", packed, -9)
        starts_offset = 28
        imports_offset = 32
        symbols_offset = imports_offset + entry_size
        symbol_pool = b"\0_example_import\0"
        payload = bytearray(struct.pack("<7I", 0, starts_offset, imports_offset, symbols_offset, 1, imports_format, symbols_format))
        payload += struct.pack("<I", 0)
        payload += entry
        payload += symbol_pool
        command = struct.pack("<IIII", 0x80000034, 16, 80, len(payload))
        return thin64(command, 1) + bytes(80 - 48) + payload

    def test_chained_import_format_1_decodes_signed_ordinal_and_name(self):
        parsed = parse_macho(self._chained_imports_command())
        details = parsed.slices[0].image.commands[0].details["chained_fixups"]
        item = details["imports"][0]
        self.assertEqual(item["library_ordinal"], -1)
        self.assertTrue(item["weak_import"])
        self.assertEqual(item["symbol_name"], "_example_import")
        self.assertEqual(item["addend"], 0)

    def test_chained_import_format_2_decodes_addend(self):
        parsed = parse_macho(self._chained_imports_command(imports_format=2))
        item = parsed.slices[0].image.commands[0].details["chained_fixups"]["imports"][0]
        self.assertEqual(item["library_ordinal"], -2)
        self.assertEqual(item["addend"], -7)

    def test_chained_import_format_3_decodes_64_bit_fields(self):
        parsed = parse_macho(self._chained_imports_command(imports_format=3))
        item = parsed.slices[0].image.commands[0].details["chained_fixups"]["imports"][0]
        self.assertEqual(item["library_ordinal"], -1)
        self.assertTrue(item["weak_import"])
        self.assertEqual(item["reserved"], 0x1234)
        self.assertEqual(item["symbol_name"], "_example_import")
        self.assertEqual(item["addend"], -9)

    def test_chained_import_rejects_name_offset_outside_symbols_pool(self):
        with self.assertRaises(MachOParseError):
            parse_macho(self._chained_imports_command(bad_name_offset=True))

    def test_chained_import_marks_compressed_symbol_pool_unsupported(self):
        parsed = parse_macho(self._chained_imports_command(symbols_format=1))
        details = parsed.slices[0].image.commands[0].details["chained_fixups"]
        self.assertFalse(details["symbols_supported"])
        self.assertIsNone(details["imports"][0]["symbol_name"])

    def test_chained_import_table_may_not_overlap_symbols_pool(self):
        # An import record cannot consume bytes that are declared as the symbol pool.
        command = struct.pack("<IIII", 0x80000034, 16, 48, 33)
        payload = struct.pack("<7I", 0, 28, 28, 30, 1, 1, 0) + bytes(5)
        with self.assertRaises(MachOParseError):
            parse_macho(thin64(command, 1) + payload)


    def _chained_fixups_multi_starts_command(self, page_starts, overflow_starts, pointer_format=0x7FFF):
        segment_size = 22 + 2 * (len(page_starts) + len(overflow_starts))
        payload = bytearray(struct.pack("<7I", 0, 28, 64, 65, 0, 1, 0))
        payload += struct.pack("<II", 1, 8)
        payload += struct.pack("<IHHQIH", segment_size, 4096, pointer_format, 0, 0, len(page_starts))
        if page_starts:
            payload += struct.pack("<" + "H" * len(page_starts), *page_starts)
        if overflow_starts:
            payload += struct.pack("<" + "H" * len(overflow_starts), *overflow_starts)
        payload += bytes(max(0, 68 - len(payload)))
        command = struct.pack("<IIII", 0x80000034, 16, 80, len(payload))
        return thin64(command, 1) + bytes(80 - 48) + payload

    def test_chained_fixups_decodes_multi_page_start_overflow_entries(self):
        parsed = parse_macho(self._chained_fixups_multi_starts_command(
            [0x8001], [0x0004, 0x8008]
        ))
        segment = parsed.slices[0].image.commands[0].details["chained_fixups"]["segments"][0]
        self.assertEqual(segment["page_start_chains"], [[4, 8]])

    def test_chained_fixups_decodes_none_and_single_page_starts(self):
        parsed = parse_macho(self._chained_fixups_multi_starts_command(
            [0xFFFF, 0x0010], []
        ))
        segment = parsed.slices[0].image.commands[0].details["chained_fixups"]["segments"][0]
        self.assertEqual(segment["page_start_chains"], [[], [0x0010]])

    def test_chained_fixups_rejects_multi_overflow_index_outside_array(self):
        with self.assertRaises(MachOParseError):
            parse_macho(self._chained_fixups_multi_starts_command(
                [0x8003], [0x0004, 0x8008]
            ))

    def test_chained_fixups_rejects_multi_overflow_without_last_marker(self):
        with self.assertRaises(MachOParseError):
            parse_macho(self._chained_fixups_multi_starts_command(
                [0x8001], [0x0004, 0x0008]
            ))




    def _chained_ptr_64_page_fixture(
        self, raw_word=0x8000000000000005, pointer_format=2, page_start=16,
        page_size=4096, segment_file_size=4096, write_word=True, additional_words=None,
    ):
        segment_file_offset = 256
        payload = bytearray(struct.pack("<7I", 0, 28, 28, 28, 0, 1, 0))
        payload += struct.pack("<II", 1, 8)
        segment_info_size = 22 + 2
        payload += struct.pack(
            "<IHHQIH", segment_info_size, page_size, pointer_format, 0, 0, 1
        )
        payload += struct.pack("<H", page_start)
        payload_file_offset = segment_file_offset + 4096
        segment_command = struct.pack(
            "<II16sQQQQIIII", 0x19, 72, b"__DATA", 0x100000000,
            4096, segment_file_offset, segment_file_size, 7, 3, 0, 0
        )
        fixups_command = struct.pack(
            "<IIII", 0x80000034, 16, payload_file_offset, len(payload)
        )
        data = bytearray(thin64(segment_command + fixups_command, 2))
        if len(data) < payload_file_offset:
            data.extend(bytes(payload_file_offset - len(data)))
        if (
            write_word and page_start >= 0 and page_start + 8 <= page_size
            and page_start + 8 <= segment_file_size
        ):
            struct.pack_into("<Q", data, segment_file_offset + page_start, raw_word)
        for offset, following_word in additional_words or []:
            if 0 <= offset and offset + 8 <= page_size and offset + 8 <= segment_file_size:
                struct.pack_into("<Q", data, segment_file_offset + offset, following_word)
        data.extend(payload)
        return bytes(data)

    def test_arm64e_unauthenticated_rebase_target_kind_differs_by_format(self):
        raw = 0x123456789 | (0xAB << 43)
        arm64e = _decode_chained_ptr_arm64e(raw, 1)
        userland = _decode_chained_ptr_arm64e(raw, 9)
        self.assertEqual(arm64e["kind"], "rebase")
        self.assertEqual(arm64e["target_kind"], "vm_address")
        self.assertEqual(userland["target_kind"], "vm_offset")
        self.assertEqual(arm64e["target"], 0x123456789)
        self.assertEqual(arm64e["high8"], 0xAB)

    def test_arm64e_unauthenticated_bind_decodes_signed_addend(self):
        raw = (1 << 62) | 0x1234 | (((1 << 19) - 3) << 32) | (5 << 51)
        decoded = _decode_chained_ptr_arm64e(raw, 9)
        self.assertEqual(decoded["kind"], "bind")
        self.assertFalse(decoded["authenticated"])
        self.assertEqual(decoded["ordinal"], 0x1234)
        self.assertEqual(decoded["addend"], -3)
        self.assertEqual(decoded["next"], 5)

    def test_arm64e_authenticated_rebase_and_bind_fields(self):
        auth_rebase = (1 << 63) | 0x12345678 | (0xCAFE << 32) | (1 << 48) | (2 << 49)
        rebase = _decode_chained_ptr_arm64e(auth_rebase, 9)
        self.assertEqual(rebase["kind"], "rebase")
        self.assertTrue(rebase["authenticated"])
        self.assertEqual(rebase["target"], 0x12345678)
        self.assertEqual(rebase["target_kind"], "runtime_offset")
        self.assertEqual(rebase["diversity"], 0xCAFE)
        self.assertTrue(rebase["address_diversity"])
        self.assertEqual(rebase["key"], 2)
        auth_bind = (1 << 63) | (1 << 62) | 0x321 | (0xBEEF << 32) | (1 << 48) | (3 << 49)
        bind = _decode_chained_ptr_arm64e(auth_bind, 9)
        self.assertEqual(bind["kind"], "bind")
        self.assertEqual(bind["ordinal"], 0x321)
        self.assertEqual(bind["diversity"], 0xBEEF)
        self.assertEqual(bind["key"], 3)

    def test_chained_import_binding_hints_classify_library_ordinals(self):
        imports = [
            {"index": 0, "library_ordinal": 0, "symbol_name": "_local", "weak_import": False, "addend": 1},
            {"index": 1, "library_ordinal": 1, "symbol_name": "_dep", "weak_import": True, "addend": -2},
            {"index": 2, "library_ordinal": -1, "symbol_name": "_main", "weak_import": False, "addend": 0},
            {"index": 3, "library_ordinal": -2, "symbol_name": "_flat", "weak_import": False, "addend": 0},
            {"index": 4, "library_ordinal": -3, "symbol_name": "_weak", "weak_import": True, "addend": 0},
            {"index": 5, "library_ordinal": 9, "symbol_name": "_missing", "weak_import": False, "addend": 0},
            {"index": 6, "library_ordinal": -4, "symbol_name": "_unknown", "weak_import": False, "addend": 0},
            {"index": 7, "library_ordinal": 1, "symbol_name": None, "weak_import": False, "addend": 0},
        ]
        local_export = {"name": "_local", "kind": "regular", "address": 64}
        bindings = _build_chained_import_binding_hints(
            imports, ["/usr/lib/libExample.dylib"], {"_local": local_export}
        )
        self.assertEqual(bindings[0]["scope"], "self")
        self.assertEqual(bindings[0]["status"], "matched_self_export")
        self.assertEqual(bindings[0]["export"], local_export)
        self.assertEqual(bindings[1]["dependency_path"], "/usr/lib/libExample.dylib")
        self.assertEqual(bindings[1]["status"], "external_dependency_not_loaded")
        self.assertTrue(bindings[1]["weak_import"])
        self.assertEqual(bindings[2]["scope"], "main_executable")
        self.assertEqual(bindings[3]["scope"], "flat_lookup")
        self.assertEqual(bindings[4]["scope"], "weak_lookup")
        self.assertEqual(bindings[5]["status"], "dependency_ordinal_out_of_range")
        self.assertEqual(bindings[6]["status"], "unsupported_special_ordinal")
        self.assertEqual(bindings[7]["status"], "symbol_name_unavailable")

    def test_chained_import_binding_hints_keep_missing_self_export_unresolved(self):
        imported = [{"index": 0, "library_ordinal": 0, "symbol_name": "_absent", "weak_import": False, "addend": 0}]
        bindings = _build_chained_import_binding_hints(imported, [], {})
        self.assertEqual(bindings[0]["scope"], "self")
        self.assertEqual(bindings[0]["status"], "self_export_not_found")
        self.assertNotIn("export", bindings[0])

    def test_export_trie_parses_regular_symbol_and_shared_prefix(self):
        trie = b"\x00\x01_foo\x00\x08\x02\x00\x2a\x00"
        exports = _parse_export_trie(trie)
        self.assertEqual(len(exports), 1)
        self.assertEqual(exports[0]["name"], "_foo")
        self.assertEqual(exports[0]["kind"], "regular")
        self.assertEqual(exports[0]["address"], 42)
        self.assertFalse(exports[0]["weak_definition"])

    def test_export_trie_parses_reexport_and_stub_resolver_terminals(self):
        reexport = bytes([10, 8, 2]) + b"_target\x00\x00"
        parsed_reexport = _parse_export_trie(reexport)
        self.assertEqual(parsed_reexport[0]["ordinal"], 2)
        self.assertEqual(parsed_reexport[0]["import_name"], "_target")
        self.assertTrue(parsed_reexport[0]["reexport"])
        stub_resolver = bytes([3, 0x10, 0x20, 0x30, 0])
        parsed_stub = _parse_export_trie(stub_resolver)
        self.assertEqual(parsed_stub[0]["stub_address"], 0x20)
        self.assertEqual(parsed_stub[0]["resolver_address"], 0x30)
        self.assertTrue(parsed_stub[0]["stub_and_resolver"])

    def test_export_trie_rejects_child_cycle_and_out_of_range_offset(self):
        cyclic = b"\x00\x01x\x00\x00"
        with self.assertRaises(MachOParseError):
            _parse_export_trie(cyclic)
        out_of_range = b"\x00\x01x\x00\x7f"
        with self.assertRaises(MachOParseError):
            _parse_export_trie(out_of_range)

    def test_export_trie_rejects_truncated_terminal_and_bad_edges(self):
        with self.assertRaises(MachOParseError):
            _parse_export_trie(b"\x05\x00")
        with self.assertRaises(MachOParseError):
            _parse_export_trie(b"\x00\x01unterminated")

    def test_export_trie_node_limit_is_enforced(self):
        with self.assertRaises(ValueError):
            _parse_export_trie(b"\x00\x00", max_nodes=0)

    def test_lc_dyld_exports_trie_command_parses_payload(self):
        trie = b"\x00\x01_foo\x00\x08\x02\x00\x2a\x00"
        command = struct.pack("<IIII", 0x80000033, 16, 48, len(trie))
        parsed = parse_macho(thin64(command, 1) + trie)
        details = parsed.slices[0].image.commands[0].details
        self.assertEqual(details["exports"][0]["name"], "_foo")

    def test_dyld_info_export_stream_parses_trie(self):
        trie = b"\x00\x01_foo\x00\x08\x02\x00\x2a\x00"
        export_offset = 80
        command = struct.pack("<12I", 0x22, 48, 0, 0, 0, 0, 0, 0, 0, 0, export_offset, len(trie))
        parsed = parse_macho(thin64(command, 1) + trie)
        stream = parsed.slices[0].image.commands[0].details["streams"]["export"]
        self.assertEqual(stream["symbols"][0]["name"], "_foo")

    def test_arm64e_shared_cache_unauthenticated_rebase_fields(self):
        raw = 0x123456789 | (0xAB << 34) | (0x155 << 42) | (0x21 << 52)
        decoded = _decode_chained_ptr_arm64e_shared_cache(raw)
        self.assertEqual(decoded["kind"], "rebase")
        self.assertFalse(decoded["authenticated"])
        self.assertEqual(decoded["target"], 0x123456789)
        self.assertEqual(decoded["target_kind"], "shared_cache_offset")
        self.assertEqual(decoded["high8"], 0xAB)
        self.assertEqual(decoded["unused"], 0x155)
        self.assertEqual(decoded["next"], 0x21)

    def test_arm64e_shared_cache_authenticated_rebase_fields(self):
        raw = (1 << 63) | 0x123456789 | (0xBEEF << 34) | (1 << 50) | (1 << 51) | (0x31 << 52)
        decoded = _decode_chained_ptr_arm64e_shared_cache(raw)
        self.assertEqual(decoded["kind"], "rebase")
        self.assertTrue(decoded["authenticated"])
        self.assertEqual(decoded["target"], 0x123456789)
        self.assertEqual(decoded["diversity"], 0xBEEF)
        self.assertTrue(decoded["address_diversity"])
        self.assertTrue(decoded["key_is_data"])
        self.assertEqual(decoded["next"], 0x31)

    def test_arm64e_shared_cache_rejects_out_of_range_word(self):
        with self.assertRaises(MachOParseError):
            _decode_chained_ptr_arm64e_shared_cache(1 << 64)

    def test_arm64e_shared_cache_chain_uses_eight_byte_next_stride(self):
        first = 0x12345678 | (1 << 52)
        second = (1 << 63) | 0x3456789
        data = self._chained_ptr_64_page_fixture(
            raw_word=first, pointer_format=13, additional_words=[(24, second)]
        )
        parsed = parse_macho(data)
        segment = parsed.slices[0].image.commands[1].details["chained_fixups"]["segments"][0]
        chains = segment["page_start_chains_decoded"]
        self.assertEqual(chains[0]["next_stride_bytes"], 8)
        self.assertEqual([word["page_offset"] for word in chains[0]["words"]], [16, 24])
    def test_arm64e_userland24_unauthenticated_bind_decodes_24_bit_ordinal(self):
        raw = (1 << 62) | 0xABCDE1 | (0x7F << 24) | (((1 << 19) - 5) << 32) | (7 << 51)
        decoded = _decode_chained_ptr_arm64e(raw, 12)
        self.assertEqual(decoded["kind"], "bind")
        self.assertEqual(decoded["ordinal"], 0xABCDE1)
        self.assertEqual(decoded["zero"], 0x7F)
        self.assertEqual(decoded["addend"], -5)
        self.assertEqual(decoded["next"], 7)

    def test_arm64e_userland24_authenticated_bind_decodes_24_bit_ordinal(self):
        raw = (1 << 63) | (1 << 62) | 0xFEDCBA | (0xA5 << 24) | (0xBEEF << 32) | (1 << 48) | (2 << 49)
        decoded = _decode_chained_ptr_arm64e(raw, 12)
        self.assertEqual(decoded["kind"], "bind")
        self.assertTrue(decoded["authenticated"])
        self.assertEqual(decoded["ordinal"], 0xFEDCBA)
        self.assertEqual(decoded["zero"], 0xA5)
        self.assertEqual(decoded["diversity"], 0xBEEF)
        self.assertTrue(decoded["address_diversity"])
        self.assertEqual(decoded["key"], 2)

    def test_arm64e_userland24_rebase_uses_vm_offset_semantics(self):
        raw = 0x12345678 | (0x456 << 51)
        decoded = _decode_chained_ptr_arm64e(raw, 12)
        self.assertEqual(decoded["kind"], "rebase")
        self.assertEqual(decoded["target_kind"], "vm_offset")

    def test_arm64e_userland24_chain_uses_eight_byte_next_stride(self):
        first = (1 << 62) | 0xABCDE1 | (1 << 51)
        second = 0x12345678
        data = self._chained_ptr_64_page_fixture(
            raw_word=first, pointer_format=12, additional_words=[(24, second)]
        )
        parsed = parse_macho(data)
        segment = parsed.slices[0].image.commands[1].details["chained_fixups"]["segments"][0]
        chains = segment["page_start_chains_decoded"]
        self.assertEqual(chains[0]["next_stride_bytes"], 8)
        self.assertEqual([word["page_offset"] for word in chains[0]["words"]], [16, 24])
    def test_arm64e_rejects_unknown_format_and_out_of_range_word(self):
        with self.assertRaises(MachOParseError):
            _decode_chained_ptr_arm64e(0, 13)
        with self.assertRaises(MachOParseError):
            _decode_chained_ptr_arm64e(1 << 64, 9)

    def test_arm64e_userland_chain_uses_eight_byte_next_stride(self):
        first = (1 << 62) | 0x1234 | (1 << 51)
        second = (1 << 63) | 0x5678
        data = self._chained_ptr_64_page_fixture(
            raw_word=first, pointer_format=9, additional_words=[(24, second)]
        )
        parsed = parse_macho(data)
        segment = parsed.slices[0].image.commands[1].details["chained_fixups"]["segments"][0]
        chains = segment["page_start_chains_decoded"]
        self.assertEqual(chains[0]["next_stride_bytes"], 8)
        self.assertEqual([word["page_offset"] for word in chains[0]["words"]], [16, 24])
    def test_chained_ptr_64_page_start_walks_next_links_with_four_byte_stride(self):
        first = (1 << 63) | 0x123 | (2 << 51)
        second = 0x456
        data = self._chained_ptr_64_page_fixture(
            raw_word=first, additional_words=[(24, second)]
        )
        parsed = parse_macho(data)
        segment = parsed.slices[0].image.commands[1].details["chained_fixups"]["segments"][0]
        chains = segment["page_start_chains_decoded"]
        self.assertEqual(len(chains), 1)
        self.assertEqual(chains[0]["next_stride_bytes"], 4)
        self.assertEqual([word["page_offset"] for word in chains[0]["words"]], [16, 24])
        self.assertEqual(chains[0]["words"][0]["decoded"]["next"], 2)
        self.assertEqual(chains[0]["words"][1]["decoded"]["next"], 0)

    def test_chained_ptr_64_next_link_may_not_escape_page(self):
        raw = (1 << 63) | (0xFFF << 51)
        data = self._chained_ptr_64_page_fixture(raw_word=raw)
        with self.assertRaises(MachOParseError):
            parse_macho(data)

    def test_chained_ptr_64_requires_supported_page_size(self):
        data = self._chained_ptr_64_page_fixture(page_size=8192, write_word=False)
        with self.assertRaises(MachOParseError):
            parse_macho(data)
    def test_chained_ptr_64_page_start_reads_word_from_matching_segment(self):
        raw = (1 << 63) | 0x123456 | (0x2A << 24) | (0x17 << 51)
        parsed = parse_macho(self._chained_ptr_64_page_fixture(raw_word=raw))
        segment = parsed.slices[0].image.commands[1].details["chained_fixups"]["segments"][0]
        self.assertTrue(segment["page_start_words_supported"])
        self.assertEqual(len(segment["page_start_words"]), 1)
        word = segment["page_start_words"][0]
        self.assertEqual(word["file_offset"], 272)
        self.assertEqual(word["raw_word"], raw)
        self.assertEqual(word["decoded"]["kind"], "bind")
        self.assertEqual(word["decoded"]["ordinal"], 0x123456)
        self.assertEqual(word["decoded"]["next"], 0x17)

    def test_chained_ptr_64_offset_page_start_reads_word(self):
        raw = 0x12345 | (0x67 << 36) | (0x12 << 44) | (0x20 << 51)
        parsed = parse_macho(self._chained_ptr_64_page_fixture(
            raw_word=raw, pointer_format=6
        ))
        segment = parsed.slices[0].image.commands[1].details["chained_fixups"]["segments"][0]
        decoded = segment["page_start_words"][0]["decoded"]
        self.assertEqual(decoded["kind"], "rebase")
        self.assertEqual(decoded["target_kind"], "vm_offset")
        self.assertEqual(decoded["target"], 0x12345)
        self.assertEqual(decoded["next"], 0x20)

    def test_chained_ptr_64_page_start_must_fit_inside_page(self):
        data = self._chained_ptr_64_page_fixture(page_start=4090, write_word=False)
        with self.assertRaises(MachOParseError):
            parse_macho(data)

    def test_chained_ptr_64_page_start_must_fit_inside_segment_file_data(self):
        data = self._chained_ptr_64_page_fixture(segment_file_size=20, write_word=False)
        with self.assertRaises(MachOParseError):
            parse_macho(data)
    def test_chained_ptr_64_bind_word_fields_are_decoded(self):
        raw = (1 << 63) | 0xABCDEF | (0x5A << 24) | (0x12345 << 32) | (0x321 << 51)
        decoded = _decode_chained_ptr_64(raw, 2)
        self.assertEqual(decoded["kind"], "bind")
        self.assertEqual(decoded["ordinal"], 0xABCDEF)
        self.assertEqual(decoded["addend"], 0x5A)
        self.assertEqual(decoded["reserved"], 0x12345)
        self.assertFalse(decoded["reserved_is_zero"])
        self.assertEqual(decoded["next"], 0x321)

    def test_chained_ptr_64_rebase_word_fields_and_target_semantics(self):
        raw = 0xABCDE | (0x7F << 36) | (0x55 << 44) | (0x456 << 51)
        vm_address = _decode_chained_ptr_64(raw, 2)
        vm_offset = _decode_chained_ptr_64(raw, 6)
        self.assertEqual(vm_address["kind"], "rebase")
        self.assertEqual(vm_address["target"], 0xABCDE)
        self.assertEqual(vm_address["target_kind"], "vm_address")
        self.assertEqual(vm_offset["target_kind"], "vm_offset")
        self.assertEqual(vm_address["high8"], 0x7F)
        self.assertEqual(vm_address["reserved"], 0x55)
        self.assertEqual(vm_address["next"], 0x456)

    def test_chained_ptr_64_rejects_unsupported_format_and_word_range(self):
        with self.assertRaises(MachOParseError):
            _decode_chained_ptr_64(0, 1)
        with self.assertRaises(MachOParseError):
            _decode_chained_ptr_64(-1, 2)
        with self.assertRaises(MachOParseError):
            _decode_chained_ptr_64(1 << 64, 6)
if __name__ == "__main__":
    unittest.main()
