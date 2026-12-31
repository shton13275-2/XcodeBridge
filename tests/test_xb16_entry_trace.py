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



class AccelerateSymbolTests(unittest.TestCase):
    def test_scene_kit_and_accelerate_imports(self):
        from pathlib import Path
        from unittest.mock import patch
        from scripts.xb16_xcode_inventory import accelerate_imports
        from scripts.xb16_compare_xcode import compare_accelerate_symbols

        dep = "/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
        scene = image("Contents/SystemFrameworks/SceneKit.framework/SceneKit",
                      ("LC_LOAD_DYLIB", dep), ("LC_LOAD_DYLIB", "/usr/lib/libSystem.B.dylib"))
        other = image("Contents/Frameworks/Other.framework/Other",
                      ("LC_LOAD_DYLIB", dep))
        unrelated = image("Contents/Frameworks/Unrelated.framework/Unrelated",
                          ("LC_LOAD_DYLIB", "/usr/lib/libSystem.B.dylib"))
        for row in (scene, other, unrelated):
            row["analysis_status"] = "x86_64"
        with patch("scripts.xb16_xcode_inventory.command", side_effect=[
            "(undefined) external _vImageDecodeVectorHalf (from Accelerate)\n"
            "(undefined) weak external _fixture (from Accelerate)\n"
            "(undefined) external _not_accelerate (from libSystem)",
            "(undefined) external _fixture (from Accelerate)"
        ]) as command:
            metadata = accelerate_imports(Path("/fixture"), [scene, other, unrelated])
        self.assertEqual(command.call_count, 2)
        self.assertEqual(metadata["status"], "collected")
        self.assertEqual(metadata["inspected_images"], 2)
        self.assertEqual(len(metadata["findings"]), 2)
        blocker, fixture = metadata["findings"]
        self.assertEqual(blocker["consumers"], [scene["path"]])
        self.assertFalse(fixture["weak"])
        self.assertEqual(fixture["consumers"], [scene["path"], other["path"]])
        rows = {dep: {"status": "runtime_file_present"}}
        calls = []
        def inspect(path):
            calls.append(path)
            return {"_fixture"}, set(), set()
        result = compare_accelerate_symbols({"accelerate_imports": metadata}, rows, Path("/darling"), inspect)
        self.assertEqual(len(calls), 1)
        self.assertEqual(result["counts"], {"not_observed_in_provider": 1, "direct_export_observed": 1})
        self.assertFalse(result["runtime_verified"])

    def test_accelerate_probe_is_bounded_and_does_not_call_symbol(self):
        from scripts.xb16_runtime_symbols import ACCELERATE, KNOWN_BLOCKER, probe_accelerate
        calls = []
        def run(binary, args):
            calls.append(args)
            return {"exit_code": 0, "timed_out": False,
                    "stdout": "PROVIDER_OPEN_OK\n" + "UNRESOLVED\n" * (len(args)-1)}
        findings = [{"dependency": ACCELERATE, "symbol": "_fixture" + str(i), "weak": False}
                    for i in range(1030)]
        result = probe_accelerate({"accelerate_symbols": {"status": "collected", "findings": findings}}, None, run)
        self.assertEqual(len(calls), 16)
        self.assertEqual(calls[0][1], KNOWN_BLOCKER[1:])
        self.assertEqual(result["counts"], {"unresolved": 1024, "not_tested_budget": 7})
        self.assertEqual(result["known_blocker"]["status"], "prior_loader_diagnostic_only")
        self.assertTrue(result["lookup_only"])

    def test_accelerate_probe_provider_open_failure(self):
        from scripts.xb16_runtime_symbols import probe_accelerate
        result = probe_accelerate({}, None, lambda *_: {
            "exit_code": 20, "timed_out": False, "stdout": "PROVIDER_OPEN_FAILED\n"})
        self.assertEqual(result["known_blocker"]["runtime_status"], "provider_open_failed")
        self.assertEqual(result["inventory_status"], "not_collected")
