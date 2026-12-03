import json, tempfile, unittest
from pathlib import Path
from scripts.compare_swift_abi_inventories import build_comparison, parse_darwin_dependencies, parse_pe_imports, parse_symbols

class SwiftABIDiffTests(unittest.TestCase):
    def test_dependency_and_symbol_parsers(self):
        self.assertEqual(parse_pe_imports("  Foundation.dll\n  KERNEL32.dll\n"), ["foundation.dll", "kernel32.dll"])
        self.assertEqual(parse_darwin_dependencies("\t/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation (compatibility version 1.0.0)\n\t/usr/lib/libSystem.B.dylib (compatibility version 1.0.0)\n"), ["Foundation.framework", "libSystem.B.dylib"])
        self.assertEqual(parse_symbols("0000000100000c50 T _xb5_abi_c_add_one\n  1 0 00001000 ?xb5_abi_c_add_one@@YAH_J@Z\n"), ["?xb5_abi_c_add_one@@YAH_J@Z", "_xb5_abi_c_add_one"])

    def test_comparison_reports_mismatches_without_claiming_compatibility(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp); win=root/"windows"; dar=root/"darwin"; win.mkdir(); dar.mkdir()
            (win/"swift-target-info.json").write_text(json.dumps({"compilerVersion":"Swift 6.4.3","target":{"triple":"x86_64-unknown-windows-msvc","arch":"x86_64","platform":"windows","pointerWidthInBits":64}}))
            (dar/"swift-target-info.json").write_text(json.dumps({"compilerVersion":"Swift 6.3.3","target":{"triple":"x86_64-apple-macosx13.0","arch":"x86_64","platform":"macosx","pointerWidthInBits":64}}))
            (win/"swift-pe-dependencies.txt").write_text("Foundation.dll\nKERNEL32.dll\n")
            (dar/"swift-darwin-dependencies.txt").write_text("\t/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation (compatibility version 1.0.0)\n")
            (win/"swift-abi-exports.txt").write_text("  1 0 00001000 xb5_abi_c_add_one\n")
            (dar/"swift-abi-exports.txt").write_text("0000000100000c50 T _xb5_abi_c_add_one\n")
            report=build_comparison(win,dar)
        self.assertTrue(report["toolchains"]["architectures_match"])
        self.assertFalse(report["toolchains"]["compiler_versions_match"])
        self.assertTrue(report["exports"]["c_abi_symbol_present_windows"])
        self.assertTrue(report["exports"]["c_abi_symbol_present_darwin"])
        self.assertEqual(report["verdict"], "evidence_only_no_abi_compatibility_claim")

    def test_rejects_missing_artifact_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            with self.assertRaisesRegex(ValueError, "cannot read JSON"): build_comparison(root,root)

if __name__ == "__main__": unittest.main()
