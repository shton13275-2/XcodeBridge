import json
import tempfile
import unittest
from pathlib import Path

from scripts.inspect_swift_runtime import build_report, main


class SwiftRuntimeInventoryTests(unittest.TestCase):
    def test_report_records_target_paths_and_pe_dependencies(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            existing = root / "runtime"
            existing.mkdir()
            (existing / "swiftCore.dll").write_bytes(b"test")
            target_info = {
                "compilerVersion": "Swift version test",
                "target": {"triple": "x86_64-unknown-windows-msvc"},
                "paths": {
                    "runtimeLibraryPaths": [str(existing), str(existing / "missing")],
                    "runtimeLibraryImportPaths": [str(existing), str(existing / "import-missing")],
                    "runtimeResourcePath": str(existing),
                },
            }
            report = build_report(
                target_info,
                "Image has the following dependencies:\n"
                "    swiftCore.dll\n    KERNEL32.dll\n"
                "    api-ms-win-crt-runtime-l1-1-0.dll\n    swiftCore.dll\n",
                ["swiftCore.dll", "swiftWinSDK.dll", "not-a-runtime.txt"],
            )

        self.assertEqual(report["schema_version"], 2)
        self.assertEqual(report["target_triple"], "x86_64-unknown-windows-msvc")
        self.assertEqual(
            [item["exists"] for item in report["runtime_library_paths"]],
            [True, False],
        )
        self.assertEqual(
            [item["exists"] for item in report["runtime_import_paths"]],
            [True, False],
        )
        self.assertEqual(report["runtime_resource_path"]["exists"], True)
        self.assertEqual(
            report["pe_import_dependencies"],
            ["api-ms-win-crt-runtime-l1-1-0.dll", "kernel32.dll", "swiftcore.dll"],
        )
        resolution = {item["name"]: item for item in report["pe_dependency_resolution"]}
        self.assertEqual(resolution["swiftcore.dll"]["status"], "found_in_swift_runtime_paths")
        self.assertEqual(len(resolution["swiftcore.dll"]["candidates"]), 1)
        self.assertEqual(resolution["kernel32.dll"]["status"], "not_found_in_swift_runtime_paths")
        self.assertEqual(
            resolution["api-ms-win-crt-runtime-l1-1-0.dll"]["status"],
            "windows_api_set_not_resolved_by_swift_inventory",
        )
        self.assertEqual(
            report["runtime_dll_inventory"],
            ["swiftcore.dll", "swiftwinsdk.dll"],
        )
        self.assertIn("not Apple Swift ABI", report["evidence_scope"])

    def test_accepts_legacy_runtime_import_paths_key(self):
        with tempfile.TemporaryDirectory() as directory:
            existing = Path(directory) / "runtime"
            existing.mkdir()
            info = {
                "target": {"triple": "x86_64-unknown-windows-msvc"},
                "paths": {
                    "runtimeLibraryPaths": [],
                    "runtimeImportPaths": [str(existing)],
                },
            }
            report = build_report(info)
        self.assertEqual(report["runtime_import_paths"], [{"path": str(existing), "exists": True}])

    def test_rejects_missing_target_triple(self):
        with self.assertRaisesRegex(ValueError, "target.triple"):
            build_report({"target": {}, "paths": {"runtimeLibraryPaths": []}})

    def test_rejects_invalid_runtime_path_array(self):
        info = {
            "target": {"triple": "x86_64-unknown-windows-msvc"},
            "paths": {"runtimeLibraryPaths": "not-an-array"},
        }
        with self.assertRaisesRegex(ValueError, "must be an array"):
            build_report(info)

    def test_cli_writes_json_report(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            runtime_dir = root / "swift-runtime"
            runtime_dir.mkdir()
            (runtime_dir / "swiftCore.dll").write_bytes(b"runtime")
            target = root / "target.json"
            dependencies = root / "dependencies.txt"
            runtime = root / "runtime.json"
            output = root / "report.json"
            target.write_text(json.dumps({
                "compilerVersion": "test",
                "target": {"triple": "x86_64-unknown-windows-msvc"},
                "paths": {
                    "runtimeLibraryPaths": [str(runtime_dir)],
                    "runtimeLibraryImportPaths": ["C:/Swift/imports"],
                },
            }), encoding="utf-8")
            dependencies.write_text("    swiftCore.dll\n", encoding="utf-8")
            runtime.write_text(json.dumps(["swiftCore.dll"]), encoding="utf-8")

            result = main([
                "--target-info", str(target),
                "--dependencies", str(dependencies),
                "--runtime-dlls", str(runtime),
                "--output", str(output),
            ])

            self.assertEqual(result, 0)
            report = json.loads(output.read_text(encoding="utf-8"))
            self.assertEqual(report["pe_import_dependencies"], ["swiftcore.dll"])
            self.assertEqual(report["runtime_dll_inventory"], ["swiftcore.dll"])
            self.assertEqual(report["runtime_import_paths"], [
                {"path": "C:/Swift/imports", "exists": False}
            ])
            self.assertEqual(
                report["pe_dependency_resolution"][0]["status"],
                "found_in_swift_runtime_paths",
            )


if __name__ == "__main__":
    unittest.main()
