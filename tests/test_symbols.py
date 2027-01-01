import unittest

from xcodebridge.macho import LoadCommand, ThinImage
from xcodebridge.symbols import resolve_chained_import_bindings


CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64_ALL = 0


def export_record(name, address=0x100, **overrides):
    record = {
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
    record.update(overrides)
    return record


def make_image(*, file_type=6, cpu_type=CPU_TYPE_ARM64,
               cpu_subtype=CPU_SUBTYPE_ARM64_ALL, dylibs=(),
               exports=(), imports=()):
    commands = []
    if file_type == 6:
        commands.append(LoadCommand(
            command=0xD, name="LC_ID_DYLIB", size=24,
            details={"path": "/fixture/libImage.dylib"},
        ))
    if exports:
        commands.append(LoadCommand(
            command=0x80000033, name="LC_DYLD_EXPORTS_TRIE", size=16,
            details={"exports": list(exports)},
        ))
    if imports:
        commands.append(LoadCommand(
            command=0x80000034, name="LC_DYLD_CHAINED_FIXUPS", size=16,
            details={"chained_fixups": {"import_bindings": list(imports)}},
        ))
    return ThinImage(
        format="Mach-O 64-bit", endian="little",
        cpu_type=cpu_type, cpu_subtype=cpu_subtype,
        file_type=file_type,
        file_type_name="MH_DYLIB" if file_type == 6 else "MH_EXECUTE",
        command_count=len(commands),
        command_bytes=sum(command.size for command in commands),
        flags=0, reserved=0, commands=commands, segments=[], symbols=[],
        dylibs=list(dylibs), rpaths=[], build_version=None,
    )


def import_record(index, ordinal, name, *, weak=False, addend=0):
    return {
        "import_index": index,
        "library_ordinal": ordinal,
        "symbol_name": name,
        "weak_import": weak,
        "addend": addend,
    }


class ChainedImportSymbolResolverTests(unittest.TestCase):
    def test_x86_64_macos_lib64_executable_can_resolve_a_plain_dylib(self):
        path = "@rpath/XB16Kit.framework/XB16Kit"
        importer = make_image(file_type=2, cpu_type=0x01000007, cpu_subtype=3 - (1 << 31),
                              dylibs=[path], imports=[import_record(0, 1, "_xb16_insertion")])
        library = make_image(cpu_type=0x01000007, cpu_subtype=3,
                             exports=[export_record("_xb16_insertion")])
        result = resolve_chained_import_bindings(importer, {path: library})[0]
        self.assertEqual(result["status"], "resolved_export_metadata")

    def test_resolves_self_export_metadata_without_creating_live_address(self):
        importer = make_image(
            exports=[export_record("_local", address=0x1234)],
            imports=[import_record(0, 0, "_local", addend=7)],
        )
        result = resolve_chained_import_bindings(importer)[0]
        self.assertEqual(result["status"], "resolved_export_metadata")
        self.assertTrue(result["resolved"])
        self.assertEqual(result["provider"], "self")
        self.assertEqual(result["export"]["address"], 0x1234)
        self.assertEqual(result["addend"], 7)
        self.assertEqual(result["resolution_mode"], "metadata_only")
        self.assertNotIn("resolved_address", result)

    def test_resolves_explicit_dependency_by_ordered_library_ordinal(self):
        path = "/Frameworks/libExample.dylib"
        importer = make_image(dylibs=[path], imports=[import_record(0, 1, "_from_dependency")])
        dependency = make_image(exports=[export_record("_from_dependency", 0x88)])
        result = resolve_chained_import_bindings(importer, {path: dependency})[0]
        self.assertEqual(result["status"], "resolved_export_metadata")
        self.assertEqual(result["dependency_index"], 0)
        self.assertEqual(result["dependency_path"], path)
        self.assertEqual(result["provider"], path)

    def test_missing_dependency_image_is_not_treated_as_missing_symbol(self):
        importer = make_image(
            dylibs=["/Frameworks/not-loaded.dylib"],
            imports=[import_record(0, 1, "_maybe_present", weak=True)],
        )
        result = resolve_chained_import_bindings(importer)[0]
        self.assertEqual(result["status"], "dependency_image_not_supplied")
        self.assertFalse(result["resolved"])

    def test_rejects_dependency_with_incompatible_cpu_subtype(self):
        path = "/Frameworks/libWrongArch.dylib"
        importer = make_image(dylibs=[path], imports=[import_record(0, 1, "_foo")])
        dependency = make_image(cpu_subtype=2, exports=[export_record("_foo")])
        result = resolve_chained_import_bindings(importer, {path: dependency})[0]
        self.assertEqual(result["status"], "dependency_architecture_mismatch")

    def test_reports_dependency_ordinal_out_of_range(self):
        importer = make_image(
            dylibs=["/Frameworks/one.dylib"],
            imports=[import_record(0, 2, "_foo")],
        )
        result = resolve_chained_import_bindings(importer)[0]
        self.assertEqual(result["status"], "dependency_ordinal_out_of_range")

    def test_main_executable_scope_requires_an_explicit_image(self):
        importer = make_image(imports=[import_record(0, -1, "_main")])
        self.assertEqual(
            resolve_chained_import_bindings(importer)[0]["status"],
            "main_executable_not_supplied",
        )
        main = make_image(file_type=2, exports=[export_record("_main", 0x44)])
        result = resolve_chained_import_bindings(importer, main_executable=main)[0]
        self.assertEqual(result["status"], "resolved_export_metadata")
        self.assertEqual(result["provider"], "main_executable")

    def test_main_executable_architecture_mismatch_is_reported(self):
        importer = make_image(imports=[import_record(0, -1, "_main")])
        main = make_image(file_type=2, cpu_subtype=2, exports=[export_record("_main")])
        result = resolve_chained_import_bindings(importer, main_executable=main)[0]
        self.assertEqual(result["status"], "main_executable_architecture_mismatch")

    def test_flat_and_weak_lookup_remain_runtime_scoped(self):
        importer = make_image(imports=[
            import_record(0, -2, "_flat"),
            import_record(1, -3, "_weak"),
        ])
        results = resolve_chained_import_bindings(importer)
        self.assertEqual(results[0]["scope"], "flat_lookup")
        self.assertEqual(results[0]["status"], "runtime_lookup_required")
        self.assertEqual(results[1]["scope"], "weak_lookup")
        self.assertEqual(results[1]["status"], "runtime_lookup_required")

    def test_missing_weak_export_is_distinguished_from_strong_missing(self):
        importer = make_image(imports=[
            import_record(0, 0, "_weak_missing", weak=True),
            import_record(1, 0, "_strong_missing"),
        ])
        results = resolve_chained_import_bindings(importer)
        self.assertEqual(results[0]["status"], "weak_symbol_not_found")
        self.assertEqual(results[1]["status"], "symbol_not_found")
        self.assertFalse(results[0]["resolved"])
        self.assertFalse(results[1]["resolved"])

    def test_follows_reexport_and_preserves_renamed_symbol(self):
        first_path = "/Frameworks/libFacade.dylib"
        second_path = "/Frameworks/libImplementation.dylib"
        importer = make_image(
            dylibs=[first_path],
            imports=[import_record(0, 1, "_public_name")],
        )
        facade = make_image(
            dylibs=[second_path],
            exports=[export_record(
                "_public_name", reexport=True, ordinal=1,
                import_name="_implementation_name",
            )],
        )
        implementation = make_image(exports=[export_record("_implementation_name", 0xA0)])
        result = resolve_chained_import_bindings(
            importer, {first_path: facade, second_path: implementation}
        )[0]
        self.assertEqual(result["status"], "resolved_export_metadata")
        self.assertEqual(result["provider"], second_path)
        self.assertEqual(result["resolved_symbol_name"], "_implementation_name")
        self.assertEqual(result["export"]["name"], "_implementation_name")
        self.assertEqual(result["reexport_chain"][0]["dependency_path"], second_path)

    def test_empty_reexport_import_name_preserves_original_symbol(self):
        facade_path = "/Frameworks/libFacade.dylib"
        target_path = "/Frameworks/libTarget.dylib"
        importer = make_image(
            dylibs=[facade_path],
            imports=[import_record(0, 1, "_same_name")],
        )
        facade = make_image(
            dylibs=[target_path],
            exports=[export_record("_same_name", reexport=True, ordinal=1, import_name="")],
        )
        target = make_image(exports=[export_record("_same_name", 0xB0)])
        result = resolve_chained_import_bindings(
            importer, {facade_path: facade, target_path: target}
        )[0]
        self.assertEqual(result["status"], "resolved_export_metadata")
        self.assertEqual(result["resolved_symbol_name"], "_same_name")

    def test_reexport_out_of_range_and_missing_target_are_explicit(self):
        facade_path = "/Frameworks/libFacade.dylib"
        importer = make_image(
            dylibs=[facade_path],
            imports=[import_record(0, 1, "_foo")],
        )
        bad_ordinal = make_image(
            exports=[export_record("_foo", reexport=True, ordinal=2, import_name="")]
        )
        self.assertEqual(
            resolve_chained_import_bindings(importer, {facade_path: bad_ordinal})[0]["status"],
            "reexport_ordinal_out_of_range",
        )
        missing_target = make_image(
            dylibs=["/Frameworks/not-provided.dylib"],
            exports=[export_record("_foo", reexport=True, ordinal=1, import_name="")],
        )
        result = resolve_chained_import_bindings(importer, {facade_path: missing_target})[0]
        self.assertEqual(result["status"], "reexport_dependency_image_not_supplied")

    def test_reexport_cycle_is_detected(self):
        first_path = "/Frameworks/libFirst.dylib"
        second_path = "/Frameworks/libSecond.dylib"
        importer = make_image(dylibs=[first_path], imports=[import_record(0, 1, "_loop")])
        first = make_image(
            dylibs=[second_path],
            exports=[export_record("_loop", reexport=True, ordinal=1, import_name="")],
        )
        second = make_image(
            dylibs=[first_path],
            exports=[export_record("_loop", reexport=True, ordinal=1, import_name="")],
        )
        result = resolve_chained_import_bindings(
            importer, {first_path: first, second_path: second}
        )[0]
        self.assertEqual(result["status"], "reexport_cycle")

    def test_conflicting_duplicate_exports_are_not_silently_selected(self):
        importer = make_image(
            exports=[export_record("_duplicate", 0x10), export_record("_duplicate", 0x20)],
            imports=[import_record(0, 0, "_duplicate")],
        )
        result = resolve_chained_import_bindings(importer)[0]
        self.assertEqual(result["status"], "ambiguous_export")

    def test_identical_duplicate_export_records_are_deduplicated(self):
        record = export_record("_same", 0x10)
        importer = make_image(
            exports=[record, dict(record)],
            imports=[import_record(0, 0, "_same")],
        )
        result = resolve_chained_import_bindings(importer)[0]
        self.assertEqual(result["status"], "resolved_export_metadata")

    def test_reexport_depth_is_bounded(self):
        first_path = "/Frameworks/libFacade.dylib"
        second_path = "/Frameworks/libTarget.dylib"
        importer = make_image(dylibs=[first_path], imports=[import_record(0, 1, "_foo")])
        facade = make_image(
            dylibs=[second_path],
            exports=[export_record("_foo", reexport=True, ordinal=1, import_name="")],
        )
        target = make_image(exports=[export_record("_foo", 0x10)])
        result = resolve_chained_import_bindings(
            importer, {first_path: facade, second_path: target}, max_reexport_hops=0
        )[0]
        self.assertEqual(result["status"], "reexport_depth_limit")

    def test_rejects_invalid_resolver_arguments(self):
        importer = make_image()
        with self.assertRaises(TypeError):
            resolve_chained_import_bindings(object())  # type: ignore[arg-type]
        with self.assertRaises(ValueError):
            resolve_chained_import_bindings(importer, max_reexport_hops=257)
        with self.assertRaises(TypeError):
            resolve_chained_import_bindings(importer, {"/bad": object()})  # type: ignore[dict-item]


if __name__ == "__main__":
    unittest.main()
