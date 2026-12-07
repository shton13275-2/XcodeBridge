import unittest

from xcodebridge.fixup_plan import build_chained_fixup_plan
from xcodebridge.macho import LoadCommand, ThinImage


CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64_ALL = 0


def export_record(name, address=0x100):
    return {
        "name": name,
        "flags": 0,
        "kind": "regular",
        "weak_definition": False,
        "reexport": False,
        "stub_and_resolver": False,
        "static_resolver": False,
        "unknown_flags": 0,
        "address": address,
    }


def make_image(
    *,
    imports=(),
    pointer_words=(),
    exports=(),
    dylibs=(),
    pointer_format=9,
    page_starts=None,
    decoded=True,
):
    commands = []
    if exports:
        commands.append(LoadCommand(
            command=0x80000033,
            name="LC_DYLD_EXPORTS_TRIE",
            size=16,
            details={"exports": list(exports)},
        ))

    import_records = [
        {
            "index": index,
            "library_ordinal": record.get("library_ordinal", 0),
            "symbol_name": record.get("symbol_name"),
            "weak_import": record.get("weak_import", False),
            "addend": record.get("addend", 0),
        }
        for index, record in enumerate(imports)
    ]
    import_bindings = [
        {
            "import_index": record["index"],
            "library_ordinal": record["library_ordinal"],
            "symbol_name": record["symbol_name"],
            "weak_import": record["weak_import"],
            "addend": record["addend"],
        }
        for record in import_records
    ]

    starts = {
        "segment_index": 0,
        "present": True,
        "page_size": 4096,
        "pointer_format": pointer_format,
        "pointer_format_name": "TEST_POINTER_FORMAT",
        "page_count": 1,
        "page_starts": [16] if page_starts is None else page_starts,
        "page_start_chains": [[16]] if page_starts is None else page_starts,
    }
    if decoded:
        starts["page_start_chains_decoded"] = [{
            "page_index": 0,
            "start_offset": 16,
            "next_stride_bytes": 8,
            "words": [
                {
                    "page_index": 0,
                    "page_offset": word.get("page_offset", 16 + index * 8),
                    "file_offset": word.get("file_offset", 272 + index * 8),
                    "raw_word": word.get("raw_word", 0),
                    "decoded": dict(word["decoded"]),
                }
                for index, word in enumerate(pointer_words)
            ],
        }]

    commands.append(LoadCommand(
        command=0x80000034,
        name="LC_DYLD_CHAINED_FIXUPS",
        size=16,
        details={
            "chained_fixups": {
                "imports": import_records,
                "import_bindings": import_bindings,
                "segments": [starts],
            }
        },
    ))
    return ThinImage(
        format="Mach-O 64-bit",
        endian="little",
        cpu_type=CPU_TYPE_ARM64,
        cpu_subtype=CPU_SUBTYPE_ARM64_ALL,
        file_type=6,
        file_type_name="MH_DYLIB",
        command_count=len(commands),
        command_bytes=sum(command.size for command in commands),
        flags=0,
        reserved=0,
        commands=commands,
        segments=[],
        symbols=[],
        dylibs=list(dylibs),
        rpaths=[],
        build_version=None,
    )


def bind_word(import_index=0, *, addend=None, authenticated=False):
    decoded = {"kind": "bind", "ordinal": import_index, "next": 0}
    if addend is not None:
        decoded["addend"] = addend
    if authenticated:
        decoded.update(
            authenticated=True,
            diversity=0x1234,
            address_diversity=True,
            key=2,
        )
    else:
        decoded["authenticated"] = False
    return {"decoded": decoded}


class ChainedFixupPlanTests(unittest.TestCase):
    def test_bind_word_links_pointer_import_index_to_resolved_export_metadata(self):
        image = make_image(
            imports=[{"symbol_name": "_local"}],
            pointer_words=[bind_word(0, addend=-3)],
            exports=[export_record("_local", 0x1234)],
        )
        plan = build_chained_fixup_plan(image)
        entry = plan["entries"][0]
        self.assertEqual(entry["kind"], "bind")
        self.assertFalse(entry["pointer_authenticated"])
        self.assertEqual(entry["import_index"], 0)
        self.assertEqual(entry["status"], "symbol_metadata_available")
        self.assertTrue(entry["symbol_metadata_available"])
        self.assertEqual(entry["symbol_resolution"]["provider"], "self")
        self.assertEqual(entry["location"]["file_offset"], 272)
        self.assertFalse(entry["applied"])
        self.assertFalse(plan["applied"])

    def test_pointer_import_index_is_not_confused_with_library_ordinal(self):
        dependency_path = "/Frameworks/libExample.dylib"
        image = make_image(
            imports=[{"library_ordinal": 1, "symbol_name": "_external"}],
            pointer_words=[bind_word(0)],
            dylibs=[dependency_path],
        )
        dependency = make_image(exports=[export_record("_external", 0x88)], pointer_words=[])
        plan = build_chained_fixup_plan(image, {dependency_path: dependency})
        entry = plan["entries"][0]
        self.assertEqual(entry["import_index"], 0)
        self.assertEqual(entry["import"]["library_ordinal"], 1)
        self.assertEqual(entry["status"], "symbol_metadata_available")
        self.assertEqual(entry["symbol_resolution"]["provider"], dependency_path)

    def test_unavailable_dependency_is_reported_without_claiming_resolution(self):
        image = make_image(
            imports=[{"library_ordinal": 1, "symbol_name": "_external"}],
            pointer_words=[bind_word(0)],
            dylibs=["/Frameworks/not-supplied.dylib"],
        )
        entry = build_chained_fixup_plan(image)["entries"][0]
        self.assertEqual(entry["status"], "dependency_image_not_supplied")
        self.assertFalse(entry.get("symbol_metadata_available", False))
        self.assertFalse(entry["applied"])

    def test_import_and_pointer_addends_are_preserved_separately(self):
        image = make_image(
            imports=[{"symbol_name": "_local", "addend": -9}],
            pointer_words=[bind_word(0, addend=-3)],
            exports=[export_record("_local")],
        )
        entry = build_chained_fixup_plan(image)["entries"][0]
        self.assertEqual(entry["pointer_addend"], -3)
        self.assertEqual(entry["import_addend"], -9)
        self.assertEqual(entry["addend_handling"], "preserved_separately_not_applied")
        self.assertNotIn("combined_addend", entry)
        self.assertNotIn("resolved_address", entry)

    def test_authenticated_bind_without_pointer_addend_preserves_auth_metadata(self):
        image = make_image(
            imports=[{"symbol_name": "_local", "addend": 5}],
            pointer_words=[bind_word(0, authenticated=True)],
            exports=[export_record("_local")],
        )
        entry = build_chained_fixup_plan(image)["entries"][0]
        self.assertIsNone(entry["pointer_addend"])
        self.assertTrue(entry["pointer_authenticated"])
        self.assertEqual(entry["pointer_authentication"]["diversity"], 0x1234)
        self.assertTrue(entry["pointer_authentication"]["address_diversity"])
        self.assertEqual(entry["pointer_authentication"]["key"], 2)
        self.assertEqual(entry["import_addend"], 5)
        self.assertTrue(entry["symbol_resolution"]["resolved"])
        self.assertEqual(entry["symbol_resolution"]["status"], "resolved_export_metadata")

    def test_rebase_word_is_kept_separate_from_symbol_bindings(self):
        image = make_image(pointer_words=[{
            "decoded": {
                "kind": "rebase",
                "target": 0x123456,
                "target_kind": "vm_offset",
                "next": 0,
            }
        }])
        plan = build_chained_fixup_plan(image)
        entry = plan["entries"][0]
        self.assertEqual(entry["kind"], "rebase")
        self.assertEqual(entry["status"], "rebase_metadata_only")
        self.assertEqual(entry["rebase"]["target_kind"], "vm_offset")
        self.assertEqual(plan["rebase_count"], 1)
        self.assertEqual(plan["bind_count"], 0)

    def test_pointer_import_ordinal_outside_import_table_is_reported(self):
        image = make_image(
            imports=[{"symbol_name": "_only_import"}],
            pointer_words=[bind_word(3)],
        )
        entry = build_chained_fixup_plan(image)["entries"][0]
        self.assertEqual(entry["status"], "pointer_import_ordinal_out_of_range")

    def test_duplicate_chain_file_locations_are_not_planned_twice(self):
        image = make_image(
            imports=[{"symbol_name": "_local"}],
            pointer_words=[
                bind_word(0),
                {"decoded": {"kind": "rebase", "target": 8, "target_kind": "vm_offset", "next": 0},
                 "file_offset": 272},
            ],
            exports=[export_record("_local")],
        )
        plan = build_chained_fixup_plan(image)
        self.assertEqual(plan["entries"][0]["status"], "symbol_metadata_available")
        self.assertEqual(plan["entries"][1]["status"], "duplicate_chain_location")

    def test_unsupported_pointer_format_is_visible_in_segment_summary(self):
        image = make_image(
            imports=[],
            pointer_words=[],
            pointer_format=7,
            page_starts=[[16]],
            decoded=False,
        )
        plan = build_chained_fixup_plan(image)
        self.assertEqual(plan["segments"][0]["status"], "unsupported_pointer_format")
        self.assertEqual(plan["entry_count"], 0)

    def test_supported_chain_without_decoded_words_is_not_reported_as_empty(self):
        image = make_image(
            pointer_words=[],
            pointer_format=9,
            page_starts=[[16]],
            decoded=False,
        )
        plan = build_chained_fixup_plan(image)
        self.assertEqual(plan["segments"][0]["status"], "chain_words_not_decoded")

    def test_rejects_non_thin_image_input(self):
        with self.assertRaises(TypeError):
            build_chained_fixup_plan(object())  # type: ignore[arg-type]


if __name__ == "__main__":
    unittest.main()
