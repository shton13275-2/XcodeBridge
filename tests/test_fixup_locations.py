import unittest

from xcodebridge.fixup_locations import map_chained_fixup_locations
from xcodebridge.macho import LoadCommand, Segment, ThinImage


def make_image(*, file_size=0x3000, vm_size=0x4000, starts=None):
    if starts is None:
        starts = {
            "segment_index": 0,
            "page_size": 0x1000,
            "page_count": 3,
            "segment_offset": 0x2000,
        }
    command = LoadCommand(
        command=0x80000034,
        name="LC_DYLD_CHAINED_FIXUPS",
        size=16,
        details={"chained_fixups": {"segments": [starts]}},
    )
    segment = Segment(
        name="__DATA",
        vm_address=0x100000000,
        vm_size=vm_size,
        file_offset=0x100,
        file_size=file_size,
        max_protection=7,
        initial_protection=3,
        section_count=0,
        sections=[],
    )
    return ThinImage(
        format="Mach-O 64-bit",
        endian="little",
        cpu_type=0x0100000C,
        cpu_subtype=0,
        file_type=6,
        file_type_name="MH_DYLIB",
        command_count=1,
        command_bytes=16,
        flags=0,
        reserved=0,
        commands=[command],
        segments=[segment],
        symbols=[],
        dylibs=[],
        rpaths=[],
        build_version=None,
    )


def make_plan(*, segment_index=0, page_index=2, page_offset=0x20, file_offset=0x2120):
    return {
        "entries": [{
            "command_index": 0,
            "kind": "bind",
            "location": {
                "segment_index": segment_index,
                "page_index": page_index,
                "page_offset": page_offset,
                "file_offset": file_offset,
            },
        }]
    }


class ChainedFixupLocationMappingTests(unittest.TestCase):
    def test_maps_file_site_to_image_relative_vm_offset(self):
        result = map_chained_fixup_locations(make_image(), make_plan())
        mapping = result["mappings"][0]
        self.assertEqual(mapping["status"], "mapped_image_relative_metadata")
        self.assertEqual(mapping["segment_relative_offset"], 0x2020)
        self.assertEqual(mapping["image_relative_vm_offset"], 0x4020)
        self.assertEqual(mapping["expected_file_offset"], 0x2120)
        self.assertFalse(mapping["runtime_address_available"])
        self.assertFalse(result["runtime_addresses_computed"])

    def test_rejects_mismatched_file_offset(self):
        result = map_chained_fixup_locations(make_image(), make_plan(file_offset=0x2128))
        self.assertEqual(result["mappings"][0]["status"], "file_offset_mismatch")
        self.assertEqual(result["invalid_count"], 1)

    def test_rejects_pointer_crossing_page_boundary(self):
        result = map_chained_fixup_locations(
            make_image(), make_plan(page_index=0, page_offset=0xFF9, file_offset=0x10F9)
        )
        self.assertEqual(result["mappings"][0]["status"], "pointer_crosses_page_boundary")

    def test_rejects_page_index_outside_starts_table(self):
        result = map_chained_fixup_locations(
            make_image(), make_plan(page_index=3, page_offset=0, file_offset=0x3100)
        )
        self.assertEqual(result["mappings"][0]["status"], "page_index_out_of_range")

    def test_rejects_pointer_outside_segment_file_data(self):
        image = make_image(file_size=0x2000)
        result = map_chained_fixup_locations(
            image, make_plan(page_index=2, page_offset=0x20, file_offset=0x2120)
        )
        self.assertEqual(result["mappings"][0]["status"], "pointer_outside_segment_file_data")

    def test_rejects_pointer_outside_segment_vm_range(self):
        image = make_image(file_size=0x3000, vm_size=0x2000)
        result = map_chained_fixup_locations(
            image, make_plan(page_index=2, page_offset=0x20, file_offset=0x2120)
        )
        self.assertEqual(result["mappings"][0]["status"], "pointer_outside_segment_vm_range")

    def test_rejects_invalid_segment_index(self):
        result = map_chained_fixup_locations(make_image(), make_plan(segment_index=4))
        self.assertEqual(result["mappings"][0]["status"], "segment_index_out_of_range")

    def test_rejects_missing_starts_segment_metadata(self):
        result = map_chained_fixup_locations(
            make_image(starts={"segment_index": 2, "page_size": 4096, "page_count": 3, "segment_offset": 0}),
            make_plan(),
        )
        self.assertEqual(result["mappings"][0]["status"], "segment_starts_metadata_missing")

    def test_rejects_image_relative_offset_overflow(self):
        starts = {
            "segment_index": 0,
            "page_size": 0x1000,
            "page_count": 3,
            "segment_offset": (1 << 64) - 1,
        }
        image = make_image(starts=starts)
        result = map_chained_fixup_locations(image, make_plan())
        self.assertEqual(result["mappings"][0]["status"], "image_relative_vm_offset_overflow")

    def test_rejects_boolean_location_fields(self):
        result = map_chained_fixup_locations(
            make_image(), make_plan(page_index=True, page_offset=0, file_offset=0x100)
        )
        self.assertEqual(result["mappings"][0]["status"], "location_metadata_invalid")

    def test_rejects_invalid_inputs(self):
        with self.assertRaises(TypeError):
            map_chained_fixup_locations(object(), {"entries": []})  # type: ignore[arg-type]
        with self.assertRaises(TypeError):
            map_chained_fixup_locations(make_image(), object())  # type: ignore[arg-type]
        with self.assertRaises(ValueError):
            map_chained_fixup_locations(make_image(), {})


if __name__ == "__main__":
    unittest.main()
