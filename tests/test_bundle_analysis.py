import struct
import tempfile
import unittest
from pathlib import Path

from xcodebridge.bundle_analysis import analyze_bundle
from xcodebridge.dependencies import analyze_files


def macho_image(dependencies=(), install_name=None):
    commands = []
    values = ([(0xD, install_name)] if install_name else []) + [
        (0xC, dependency) for dependency in dependencies
    ]
    for command_id, value in values:
        encoded = value.encode("utf-8") + b"\0"
        command_size = (24 + len(encoded) + 3) & ~3
        commands.append(
            struct.pack("<IIIIII", command_id, command_size, 24, 0, 0, 0)
            + encoded + b"\0" * (command_size - 24 - len(encoded))
        )
    command_bytes = b"".join(commands)
    return (
        struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 6,
                    len(commands), len(command_bytes), 0, 0)
        + command_bytes
    )


class BundleAnalysisTests(unittest.TestCase):
    def test_discovers_and_analyzes_bundle_macho_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            app = root / "Contents" / "Developer" / "Applications" / "Tool.app" / "Tool"
            library = root / "Contents" / "Frameworks" / "Example.framework" / "Example"
            app.parent.mkdir(parents=True)
            library.parent.mkdir(parents=True)
            app.write_bytes(macho_image(["@rpath/Example"]))
            library.write_bytes(macho_image(install_name="@rpath/Example"))
            report = analyze_bundle(root)

        self.assertEqual(report["status"], "complete")
        self.assertEqual(report["summary"]["macho_files_discovered"], 2)
        self.assertEqual(report["summary"]["images_parsed"], 2)
        self.assertEqual(report["dependency_analysis"]["dependencies"][0]["resolution"], "resolved_exact")
        framework = next(item for item in report["bundle_binary_relationships"] if item["kind"] == "framework_bundle")
        self.assertTrue(framework["contains_macho"])
        self.assertEqual(framework["macho_files"], ["Contents/Frameworks/Example.framework/Example"])
        self.assertTrue(report["evidence_assessment"]["all_discovered_macho_files_parsed"])
        self.assertFalse(report["evidence_assessment"]["xcode_runtime_compatibility_established"])

    def test_framework_dependency_inventory_correlates_local_and_system_frameworks(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            app = root / "Contents" / "Developer" / "Applications" / "Tool.app" / "Tool"
            framework = root / "Contents" / "Frameworks" / "Example.framework" / "Versions" / "A" / "Example"
            app.parent.mkdir(parents=True)
            framework.parent.mkdir(parents=True)
            app.write_bytes(macho_image(["@rpath/Example.framework/Versions/A/Example"]))
            framework.write_bytes(macho_image(
                dependencies=["/System/Library/Frameworks/Foundation.framework/Foundation"],
                install_name="@rpath/Example.framework/Versions/A/Example",
            ))
            report = analyze_bundle(root)

        inventory = report["framework_dependency_inventory"]
        self.assertEqual(inventory["schema_version"], 1)
        self.assertEqual(inventory["summary"]["framework_bundles"], 1)
        local = next(item for item in inventory["references"] if item["framework_name"] == "Example")
        system = next(item for item in inventory["references"] if item["framework_name"] == "Foundation")
        self.assertEqual(local["scope"], "bundle_framework")
        self.assertEqual(local["resolution"], "resolved_exact")
        self.assertTrue(local["target_framework"].endswith("Example.framework"))
        self.assertEqual(system["scope"], "system_framework")
        self.assertEqual(system["resolution"], "system_dependency")
        example = inventory["frameworks"][0]
        self.assertEqual(len(example["macho_images"]), 1)
        self.assertTrue(example["referenced_by_non_framework_image"])
        self.assertEqual(example["outgoing_references"], [
            "/System/Library/Frameworks/Foundation.framework/Foundation"
        ])

    def test_unresolved_reference_to_known_framework_is_not_marked_resolved(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            app = root / "Contents" / "MacOS" / "Xcode"
            framework = root / "Contents" / "Frameworks" / "Missing.framework"
            app.parent.mkdir(parents=True)
            framework.mkdir(parents=True)
            app.write_bytes(macho_image(["@rpath/Missing.framework/Missing"]))
            report = analyze_bundle(root)

        reference = report["framework_dependency_inventory"]["references"][0]
        self.assertEqual(reference["framework_name"], "Missing")
        self.assertEqual(reference["scope"], "bundle_framework_unresolved")
        self.assertEqual(reference["resolution"], "requires_rpath_expansion")
        self.assertIsNone(reference["target_framework"])

    def test_dyld_tokens_are_not_misreported_as_resolved(self):
        with tempfile.TemporaryDirectory() as temporary:
            binary = Path(temporary) / "Tool"
            binary.write_bytes(macho_image([
                "@loader_path/../Frameworks/libA.dylib",
                "@executable_path/../Frameworks/libB.dylib",
                "@rpath/libC.dylib",
            ]))
            report = analyze_files([binary])
        self.assertEqual(
            [edge["resolution"] for edge in report["dependencies"]],
            ["requires_dyld_context", "requires_dyld_context", "requires_rpath_expansion"],
        )

    def test_oversized_binary_is_skipped_and_report_is_partial(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            binary = root / "Contents" / "Tool"
            binary.parent.mkdir(parents=True)
            binary.write_bytes(macho_image() + b"x" * 20)
            report = analyze_bundle(root, max_file_size=16)
        self.assertEqual(report["status"], "partial")
        self.assertEqual(report["summary"]["macho_files_skipped"], 1)
        self.assertEqual(report["skipped_files"][0]["status"], "size_limit_exceeded")
        self.assertEqual(report["evidence_assessment"]["macho_coverage"], "partial_or_failed")

    def test_macho_file_limit_is_reported_as_partial(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "Xcode.app"
            folder = root / "Contents"
            folder.mkdir(parents=True)
            for name in ("A", "B"):
                (folder / name).write_bytes(macho_image())
            report = analyze_bundle(root, max_macho_files=1)
        self.assertEqual(report["status"], "partial")
        self.assertIn("max_macho_files_reached", report["summary"]["truncated_reasons"])
        self.assertEqual(report["summary"]["macho_files_selected"], 1)

    def test_empty_bundle_reports_no_macho_and_no_compatibility_claim(self):
        with tempfile.TemporaryDirectory() as temporary:
            report = analyze_bundle(temporary)
        evidence = report["evidence_assessment"]
        self.assertEqual(evidence["macho_coverage"], "no_macho_files_found")
        self.assertFalse(evidence["all_discovered_macho_files_parsed"])
        self.assertFalse(evidence["xcode_runtime_compatibility_established"])
        self.assertFalse(evidence["xcode_launch_established"])

    def test_rejects_invalid_limits(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            with self.assertRaisesRegex(ValueError, "max_macho_files"):
                analyze_bundle(root, max_macho_files=0)
            with self.assertRaisesRegex(ValueError, "max_file_size"):
                analyze_bundle(root, max_file_size=0)


if __name__ == "__main__":
    unittest.main()
