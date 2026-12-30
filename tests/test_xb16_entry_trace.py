import tempfile
import unittest

from scripts.xb16_compare_xcode import compare


def image(path, *loads):
    return {"path": path, "load_commands": [
        {"kind": kind, "path": dep} for kind, dep in loads]}


class EntryTraceTests(unittest.TestCase):
    def test_inherited_paths_cycles_and_optional_edges(self):
        strong = "LC_LOAD_DYLIB"
        main = image("Contents/MacOS/Xcode",
                     ("LC_RPATH", "@executable_path/../Frameworks"),
                     (strong, "@rpath/A.framework/Versions/A/A"),
                     ("LC_LOAD_WEAK_DYLIB", "/System/optional"))
        a = image("Contents/Frameworks/A.framework/A",
                  ("LC_REEXPORT_DYLIB", "@rpath/B"),
                  (strong, "@loader_path/../../../B"))
        a["real_path"] = "Contents/Frameworks/A.framework/Versions/A/A"
        b = image("Contents/Frameworks/B", (strong, "@executable_path/Xcode"),
                  (strong, "/usr/lib/missing"), (strong, "@rpath/unknown"))
        unused = image("Unused", (strong, "/System/unused"))
        with tempfile.TemporaryDirectory() as root:
            trace = compare({"entry": main["path"], "images": [main, a, b, unused],
                             "xcode_version": "fixture"}, root)["entry_trace"]
        chain = [x["path"] for x in (main, a, b)]
        self.assertEqual(trace["missing_chains"], {"/usr/lib/missing": chain + ["/usr/lib/missing"]})
        self.assertEqual(trace["unresolved"], [chain + ["@rpath/unknown"]])
        self.assertEqual(trace["visited"], sorted(chain))


class EntrySymbolTests(unittest.TestCase):
    def test_imports_and_provider_evidence(self):
        from pathlib import Path
        from scripts.xb16_xcode_inventory import parse_entry_imports
        from scripts.xb16_compare_xcode import compare_entry_symbols

        inventory = {"entry_imports": parse_entry_imports(
            "(undefined) external _foo (from libSystem)\n"
            "(undefined) weak external _bar (from libSystem)\n"
            "(undefined) external _baz (from libSystem.B)\n"
            "(undefined) external _missing (from libSystem)\n"
            "(undefined) external _unmapped (from Other)\n"
            "(undefined) malformed\n")}
        dep = "/usr/lib/libSystem.B.dylib"
        rows = {dep: {"dependency": dep, "entry_load_kinds": ["LC_LOAD_DYLIB"],
                      "status": "runtime_file_present"}}
        calls = []
        def inspect(path):
            calls.append(path)
            return {"_foo"}, {"_bar"}, {"_baz"}
        result = compare_entry_symbols(inventory, rows, Path("/darling"), inspect)
        self.assertEqual(result["unparsed_lines"], 1)
        self.assertEqual(len(calls), 1)
        self.assertTrue(result["findings"][1]["weak"])
        self.assertFalse(result["runtime_verified"])
        self.assertEqual(result["counts"], {
            "direct_export_observed": 1, "reexport_observed": 1,
            "external_definition_observed": 1, "not_observed_in_provider": 1,
            "provider_unmapped": 1})
        failed = compare_entry_symbols(inventory, rows, Path("/darling"),
                                       lambda path: (_ for _ in ()).throw(ValueError("invalid")))
        self.assertEqual(failed["counts"]["provider_inspection_failed"], 4)

    def test_real_thin_dylib_symbol_table(self):
        import struct
        from pathlib import Path
        from scripts.xb16_compare_xcode import inspect_provider
        strings = b"\0_test_symbol\0"
        header = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 6, 1, 24, 0, 0)
        symtab = struct.pack("<IIIIII", 2, 24, 56, 1, 72, len(strings))
        symbol = struct.pack("<IBBHQ", 1, 0x03, 0, 0, 0x1234)
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "libTest.dylib"
            path.write_bytes(header + symtab + symbol + strings)
            self.assertEqual(inspect_provider(path), (set(), set(), {"_test_symbol"}))
