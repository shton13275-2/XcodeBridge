import unittest

from xcodebridge.fixup_values import calculate_chained_bind_addends


def bind_entry(pointer_format, pointer_addend, import_addend, *, authenticated=False):
    return {
        "kind": "bind",
        "pointer_format": pointer_format,
        "pointer_authenticated": authenticated,
        "pointer_addend": pointer_addend,
        "import_addend": import_addend,
        "import_index": 0,
        "import": {"index": 0, "addend": import_addend},
        "symbol_metadata_available": True,
    }


class ChainedBindAddendCalculationTests(unittest.TestCase):
    def test_adds_unsigned_8_bit_addend_for_64_pointer(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(2, 0xFE, -3)]
        })
        entry = result["entries"][0]
        self.assertEqual(entry["status"], "combined_addend_available")
        self.assertEqual(entry["combined_addend"], 251)
        self.assertEqual(entry["pointer_addend_encoding"], "unsigned_8")
        self.assertFalse(result["addends_applied"])
        self.assertFalse(entry["runtime_symbol_address_available"])

    def test_adds_unsigned_8_bit_addend_for_64_offset_pointer(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(6, 255, 1)]
        })
        self.assertEqual(result["entries"][0]["combined_addend"], 256)

    def test_adds_signed_19_bit_arm64e_addend(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(9, -(1 << 18), 12)]
        })
        entry = result["entries"][0]
        self.assertEqual(entry["combined_addend"], -(1 << 18) + 12)
        self.assertEqual(entry["pointer_addend_encoding"], "signed_19")

    def test_supports_userland24_signed_addend(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(12, (1 << 18) - 1, -4)]
        })
        self.assertEqual(result["entries"][0]["combined_addend"], (1 << 18) - 5)

    def test_supports_arm64e_signed_addend(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(1, -7, 20)]
        })
        self.assertEqual(result["entries"][0]["combined_addend"], 13)

    def test_authenticated_arm64e_bind_uses_zero_pointer_addend(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(1, None, -8, authenticated=True)]
        })
        entry = result["entries"][0]
        self.assertEqual(entry["effective_pointer_addend"], 0)
        self.assertEqual(entry["combined_addend"], -8)
        self.assertEqual(
            entry["pointer_addend_encoding"], "no_embedded_addend_authenticated"
        )

    def test_rejects_authenticated_bind_with_pointer_addend(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(9, 1, 2, authenticated=True)]
        })
        self.assertEqual(
            result["entries"][0]["status"], "authenticated_bind_has_embedded_addend"
        )

    def test_rejects_boolean_and_out_of_range_pointer_addends(self):
        entries = [
            bind_entry(2, True, 0),
            bind_entry(2, 256, 0),
            bind_entry(9, 1 << 18, 0),
        ]
        result = calculate_chained_bind_addends({"entries": entries})
        self.assertEqual(
            [item["status"] for item in result["entries"]],
            ["pointer_addend_out_of_range"] * 3,
        )
        self.assertEqual(result["invalid_count"], 3)

    def test_rejects_inconsistent_import_addend_copy(self):
        entry = bind_entry(2, 1, 5)
        entry["import_addend"] = 4
        result = calculate_chained_bind_addends({"entries": [entry]})
        self.assertEqual(
            result["entries"][0]["status"],
            "import_addend_invalid_or_inconsistent",
        )

    def test_rejects_import_index_mismatch(self):
        entry = bind_entry(2, 1, 5)
        entry["import"]["index"] = 1
        result = calculate_chained_bind_addends({"entries": [entry]})
        self.assertEqual(
            result["entries"][0]["status"], "import_record_index_mismatch"
        )

    def test_preserves_non_bind_entries_as_skipped(self):
        result = calculate_chained_bind_addends({
            "entries": [{"kind": "rebase", "pointer_format": 6}]
        })
        self.assertEqual(result["entries"][0]["status"], "not_a_bind_entry")
        self.assertEqual(result["calculated_count"], 0)
        self.assertEqual(result["skipped_count"], 1)

    def test_does_not_claim_support_for_shared_cache_pointer_format(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(13, 1, 5)]
        })
        self.assertEqual(
            result["entries"][0]["status"], "unsupported_bind_pointer_format"
        )

    def test_rejects_missing_import_records_and_invalid_inputs(self):
        entry = bind_entry(2, 1, 0)
        entry.pop("import")
        result = calculate_chained_bind_addends({"entries": [entry]})
        self.assertEqual(result["entries"][0]["status"], "import_record_missing")
        with self.assertRaises(TypeError):
            calculate_chained_bind_addends(object())  # type: ignore[arg-type]
        with self.assertRaises(ValueError):
            calculate_chained_bind_addends({})


    def test_rejects_missing_unauthenticated_arm64e_pointer_addend(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(9, None, 0)]
        })
        self.assertEqual(
            result["entries"][0]["status"], "pointer_addend_out_of_range"
        )

    def test_rejects_invalid_pointer_format_and_authentication_flag(self):
        format_entry = bind_entry(2, 1, 0)
        format_entry["pointer_format"] = True
        auth_entry = bind_entry(9, 1, 0)
        auth_entry["pointer_authenticated"] = 1
        result = calculate_chained_bind_addends({
            "entries": [format_entry, auth_entry]
        })
        self.assertEqual(
            [item["status"] for item in result["entries"]],
            [
                "pointer_format_invalid",
                "pointer_authentication_metadata_invalid",
            ],
        )

    def test_rejects_signed_64_bit_combined_addend_overflow(self):
        result = calculate_chained_bind_addends({
            "entries": [bind_entry(2, 1, (1 << 63) - 1)]
        })
        self.assertEqual(
            result["entries"][0]["status"], "combined_addend_overflow"
        )
        self.assertEqual(result["invalid_count"], 1)


if __name__ == "__main__":
    unittest.main()
