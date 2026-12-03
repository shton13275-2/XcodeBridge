import unittest

from scripts.compare_swift_platforms import build_comparison, macho_dependency_names


class SwiftPlatformComparisonTests(unittest.TestCase):
    def setUp(self):
        self.windows = {
            "compiler_version": "Swift version 6.4.3 (swift-6.4.3-RELEASE)",
            "target_triple": "x86_64-unknown-windows-msvc",
            "runtime_library_paths": [{"path": "C:/Swift/usr/bin", "exists": True}],
            "pe_import_dependencies": [
                "Foundation.dll", "swiftCore.dll", "KERNEL32.dll"
            ],
        }
        self.darwin = {
            "compilerVersion": "Swift version 6.4.3 (swift-6.4.3-RELEASE)",
            "target": {
                "triple": "x86_64-apple-macosx15.0",
                "platform": "macosx",
                "arch": "x86_64",
                "pointerWidthInBits": 64,
            },
            "paths": {"runtimeLibraryPaths": []},
        }
        self.dependencies = (
            "probe:\n"
            "\t/usr/lib/libswiftCore.dylib (compatibility version 1.0.0, current version 6.4.3)\n"
            "\t/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation "
            "(compatibility version 300.0.0, current version 4000.0.0)\n"
        )

    def test_extracts_macho_load_dependencies(self):
        names = macho_dependency_names(self.dependencies)
        self.assertEqual(len(names), 2)
        self.assertTrue(any(name.endswith("libswiftCore.dylib") for name in names))

    def test_reports_matching_release_and_architecture_without_claiming_abi(self):
        report = build_comparison(self.windows, self.darwin, self.dependencies)
        self.assertTrue(report["compiler"]["semantic_versions_match"])
        self.assertTrue(report["targets"]["architecture_matches"])
        self.assertEqual(report["binary_formats"]["windows"], "PE/COFF")
        self.assertEqual(report["binary_formats"]["darwin"], "Mach-O")
        self.assertFalse(report["interpretation"]["abi_compatibility_established"])
        self.assertEqual(len(report["dependencies"]["darwin_framework_imports"]), 1)

    def test_reports_version_mismatch(self):
        darwin = dict(self.darwin)
        darwin["compilerVersion"] = "Swift version 6.4.2"
        report = build_comparison(self.windows, darwin, self.dependencies)
        self.assertFalse(report["compiler"]["semantic_versions_match"])

    def test_reports_architecture_mismatch(self):
        darwin = dict(self.darwin)
        darwin["target"] = dict(self.darwin["target"], arch="arm64")
        report = build_comparison(self.windows, darwin, self.dependencies)
        self.assertFalse(report["targets"]["architecture_matches"])

    def test_rejects_missing_target_information(self):
        with self.assertRaisesRegex(ValueError, "target.triple"):
            build_comparison(self.windows, {"target": {}, "paths": {}}, "")


if __name__ == "__main__":
    unittest.main()
