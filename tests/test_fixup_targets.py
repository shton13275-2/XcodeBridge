import unittest

from xcodebridge.fixup_targets import calculate_chained_rebase_targets
from xcodebridge.macho import Segment, ThinImage


def make_image(text_vm_address=0x100000000, *, include_text=True, duplicate_text=False):
    segments = []
    if include_text:
        segments.append(Segment(
            name="__TEXT",
            vm_address=text_vm_address,
            vm_size=0x4000,
            file_offset=0,
            file_size=0x4000,
            max_protection=5,
            initial_protection=5,
            section_count=0,
            sections=[],
        ))
    if duplicate_text:
        segments.append(Segment(
            name="__TEXT",
            vm_address=text_vm_address + 0x1000,
            vm_size=0x1000,
            file_offset=0x4000,
            file_size=0x1000,
            max_protection=5,
            initial_protection=5,
            section_count=0,
            sections=[],
        ))
    return ThinImage(
        format="Mach-O 64-bit",
        endian="little",
        cpu_type=0x0100000C,
        cpu_subtype=0,
        file_type=6,
        file_type_name="MH_DYLIB",
        command_count=0,
        command_bytes=0,
        flags=0,
        reserved=0,
        commands=[],
        segments=segments,
        symbols=[],
        dylibs=[],
        rpaths=[],
        build_version=None,
    )


def rebase_entry(pointer_format, target, target_kind, **metadata):
    decoded = {
        "pointer_format": pointer_format,
        "kind": "rebase",
        "target": target,
        "target_kind": target_kind,
        **metadata,
    }
    return {
        "kind": "rebase",
        "pointer_format": pointer_format,
        "rebase": decoded,
        "command_index": 0,
        "chain_index": 0,
        "word_index": 0,
    }


class ChainedRebaseTargetTests(unittest.TestCase):
    def calculate(self, entry, image=None):
        return calculate_chained_rebase_targets(
            image or make_image(), {"entries": [entry]}
        )["entries"][0]

    def test_generic64_vm_address_becomes_image_relative_offset(self):
        result = self.calculate(rebase_entry(
            2, 0x100001234, "vm_address", high8=0xAB,
            reserved=0, reserved_is_zero=True,
        ))
        self.assertEqual(result["status"], "image_relative_target_metadata_available")
        self.assertEqual(result["preferred_load_address"], 0x100000000)
        self.assertEqual(result["image_relative_vm_offset"], 0x1234)
        self.assertEqual(result["high8"], 0xAB)
        self.assertEqual(
            result["image_relative_vm_offset_with_high8"],
            (0xAB << 56) | 0x1234,
        )

    def test_arm64e_vm_address_becomes_image_relative_offset(self):
        result = self.calculate(rebase_entry(
            1, 0x100002468, "vm_address",
            authenticated=False, high8=0xFE, next=0,
        ))
        self.assertEqual(result["image_relative_vm_offset"], 0x2468)
        self.assertEqual(result["image_relative_vm_offset_with_high8"], (0xFE << 56) | 0x2468)

    def test_generic64_offset_does_not_subtract_preferred_address(self):
        result = self.calculate(rebase_entry(
            6, 0x3456, "vm_offset", high8=0x7F,
            reserved=0, reserved_is_zero=True,
        ))
        self.assertNotIn("preferred_load_address", result)
        self.assertEqual(result["image_relative_vm_offset"], 0x3456)
        self.assertEqual(result["image_relative_vm_offset_with_high8"], (0x7F << 56) | 0x3456)

    def test_arm64e_userland_offset_is_used_directly(self):
        result = self.calculate(rebase_entry(
            9, 0x4567, "vm_offset", authenticated=False,
            high8=0xAA, next=0,
        ))
        self.assertEqual(result["image_relative_vm_offset"], 0x4567)

    def test_arm64e_userland24_offset_is_used_directly(self):
        result = self.calculate(rebase_entry(
            12, 0x5678, "vm_offset", authenticated=False,
            high8=0xBB, next=0,
        ))
        self.assertEqual(result["image_relative_vm_offset"], 0x5678)

    def test_authenticated_arm64e_target_is_image_relative_runtime_offset(self):
        result = self.calculate(rebase_entry(
            1, 0x789A, "runtime_offset",
            authenticated=True, diversity=0x1234,
            address_diversity=True, key=2,
        ))
        self.assertEqual(result["image_relative_vm_offset"], 0x789A)
        self.assertIsNone(result["high8"])
        self.assertEqual(result["authentication_metadata"], {
            "diversity": 0x1234, "address_diversity": True, "key": 2,
        })
        self.assertFalse(result["pointer_authentication_performed"])

    def test_authenticated_userland_and_userland24_runtime_offsets(self):
        for pointer_format in (9, 12):
            with self.subTest(pointer_format=pointer_format):
                result = self.calculate(rebase_entry(
                    pointer_format, 0x2345, "runtime_offset",
                    authenticated=True, diversity=0x55,
                    address_diversity=False, key=0,
                ))
                self.assertEqual(result["image_relative_vm_offset"], 0x2345)

    def test_shared_cache_unauthenticated_target_stays_cache_relative(self):
        result = self.calculate(rebase_entry(
            13, 0x123456, "shared_cache_offset",
            authenticated=False, high8=0xCC, unused=0, unused_is_zero=True,
        ))
        self.assertEqual(result["status"], "shared_cache_target_metadata_available")
        self.assertEqual(result["target_coordinate_space"], "shared_cache_relative")
        self.assertEqual(result["shared_cache_offset"], 0x123456)
        self.assertEqual(
            result["shared_cache_offset_with_high8"], (0xCC << 56) | 0x123456
        )
        self.assertNotIn("image_relative_vm_offset", result)
        self.assertFalse(result["runtime_address_available"])

    def test_shared_cache_authenticated_target_preserves_pac_metadata(self):
        result = self.calculate(rebase_entry(
            13, 0x123456, "shared_cache_offset",
            authenticated=True, diversity=0xBEEF,
            address_diversity=True, key_is_data=True,
        ))
        self.assertEqual(result["shared_cache_offset"], 0x123456)
        self.assertEqual(result["authentication_metadata"], {
            "diversity": 0xBEEF,
            "address_diversity": True,
            "key_is_data": True,
        })
        self.assertIsNone(result["high8"])

    def test_rejects_vm_address_below_preferred_load_address(self):
        result = self.calculate(rebase_entry(
            2, 0x0FFFFFFF0, "vm_address", high8=0,
            reserved=0, reserved_is_zero=True,
        ))
        self.assertEqual(result["status"], "preferred_address_subtraction_underflow")

    def test_rejects_missing_or_ambiguous_text_segment_when_needed(self):
        entry = rebase_entry(2, 0x100001000, "vm_address", high8=0, reserved_is_zero=True)
        missing = self.calculate(entry, make_image(include_text=False))
        ambiguous = self.calculate(entry, make_image(duplicate_text=True))
        self.assertEqual(missing["status"], "preferred_load_address_missing")
        self.assertEqual(ambiguous["status"], "preferred_load_address_ambiguous")

    def test_rejects_wrong_target_kind(self):
        result = self.calculate(rebase_entry(
            6, 0x1000, "vm_address", high8=0,
            reserved=0, reserved_is_zero=True,
        ))
        self.assertEqual(result["status"], "target_kind_mismatch")
        self.assertEqual(result["expected_target_kind"], "vm_offset")

    def test_rejects_target_field_out_of_range_and_boolean(self):
        entries = [
            rebase_entry(9, 1 << 43, "vm_offset", authenticated=False, high8=0),
            rebase_entry(9, True, "vm_offset", authenticated=False, high8=0),
        ]
        result = calculate_chained_rebase_targets(make_image(), {"entries": entries})
        self.assertEqual(
            [item["status"] for item in result["entries"]],
            ["target_field_out_of_range", "target_field_out_of_range"],
        )

    def test_rejects_invalid_high8_and_reserved_bits(self):
        entries = [
            rebase_entry(6, 1, "vm_offset", high8=256, reserved_is_zero=True),
            rebase_entry(2, 1, "vm_address", high8=0, reserved_is_zero=False),
        ]
        result = calculate_chained_rebase_targets(make_image(), {"entries": entries})
        self.assertEqual(
            [item["status"] for item in result["entries"]],
            ["high8_field_invalid", "reserved_bits_nonzero"],
        )

    def test_rejects_invalid_authentication_metadata(self):
        result = self.calculate(rebase_entry(
            9, 1, "runtime_offset", authenticated=True,
            diversity=0x10000, address_diversity=True, key=0,
        ))
        self.assertEqual(result["status"], "authentication_metadata_invalid")

    def test_rejects_mismatched_pointer_format_and_authentication_flag(self):
        mismatch = rebase_entry(9, 0x100, "vm_offset", authenticated=False, high8=0)
        mismatch["rebase"]["pointer_format"] = 12
        bad_auth = rebase_entry(6, 0x100, "vm_offset", authenticated=True, high8=0)
        result = calculate_chained_rebase_targets(make_image(), {
            "entries": [mismatch, bad_auth]
        })
        self.assertEqual(
            [item["status"] for item in result["entries"]],
            ["pointer_format_mismatch", "unexpected_authentication_flag"],
        )

    def test_unsupported_format_is_not_misinterpreted(self):
        result = self.calculate(rebase_entry(
            14, 0x123, "vm_offset", authenticated=False, high8=0
        ))
        self.assertEqual(result["status"], "unsupported_rebase_pointer_format")

    def test_bind_entries_are_preserved_as_skipped(self):
        result = calculate_chained_rebase_targets(make_image(), {
            "entries": [{"kind": "bind", "pointer_format": 9}]
        })
        self.assertEqual(result["entries"][0]["status"], "not_a_rebase_entry")
        self.assertEqual(result["skipped_count"], 1)

    def test_rejects_invalid_inputs(self):
        with self.assertRaises(TypeError):
            calculate_chained_rebase_targets(object(), {"entries": []})  # type: ignore[arg-type]
        with self.assertRaises(TypeError):
            calculate_chained_rebase_targets(make_image(), object())  # type: ignore[arg-type]
        with self.assertRaises(ValueError):
            calculate_chained_rebase_targets(make_image(), {})


if __name__ == "__main__":
    unittest.main()
