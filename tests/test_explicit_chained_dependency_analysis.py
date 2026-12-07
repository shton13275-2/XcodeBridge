import sys
import tempfile
import unittest
from pathlib import Path

from xcodebridge.chained_file_analysis import analyze_chained_fixup_file

sys.path.insert(0, str(Path(__file__).parent / "xb9"))
from generate_macho_chained_bind_dependency_fixtures import (
    IMPORT_INSTALL_NAME,
    EXPORTED_SYMBOL,
    build_dependency_fixture,
    build_main_fixture,
)


class ExplicitChainedDependencyAnalysisTests(unittest.TestCase):
    def test_explicit_dependency_resolves_external_export_metadata(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            main_path = root / "main.macho"
            dependency_path = root / "libExample.dylib"
            main_path.write_bytes(build_main_fixture())
            dependency_path.write_bytes(build_dependency_fixture())

            report = analyze_chained_fixup_file(
                main_path,
                dependency_paths={IMPORT_INSTALL_NAME: dependency_path},
            )

        self.assertEqual(report["summary"]["fixup_entries"], 1)
        self.assertEqual(report["summary"]["dependency_files_supplied"], 1)
        self.assertEqual(report["summary"]["dependency_images_selected_across_slices"], 1)
        self.assertEqual(report["summary"]["ready_count"], 1)
        self.assertEqual(report["summary"]["unresolved_count"], 0)

        slice_report = report["slices"][0]
        self.assertEqual(
            slice_report["dependency_selection"][0]["status"],
            "dependency_image_selected",
        )
        entry = slice_report["analysis"]["entries"][0]
        self.assertEqual(entry["kind"], "bind")
        self.assertEqual(entry["status"], "bind_metadata_ready")
        self.assertEqual(
            entry["plan_entry"]["symbol_resolution"]["status"],
            "resolved_export_metadata",
        )
        self.assertEqual(
            entry["plan_entry"]["symbol_resolution"]["symbol_name"],
            EXPORTED_SYMBOL.decode("ascii"),
        )
        self.assertEqual(entry["bind_addend"]["combined_addend"], 0)
        self.assertFalse(report["execution_boundary"]["image_loaded"])
        self.assertFalse(report["execution_boundary"]["fixups_applied"])
        self.assertFalse(report["execution_boundary"]["memory_modified"])

    def test_external_import_stays_unresolved_without_explicit_dependency(self):
        with tempfile.TemporaryDirectory() as temporary:
            main_path = Path(temporary) / "main.macho"
            main_path.write_bytes(build_main_fixture())
            report = analyze_chained_fixup_file(main_path)

        self.assertEqual(report["summary"]["unresolved_count"], 1)
        entry = report["slices"][0]["analysis"]["entries"][0]
        self.assertEqual(entry["status"], "symbol_metadata_unavailable")
        self.assertEqual(
            entry["plan_entry"]["symbol_resolution"]["status"],
            "dependency_image_not_supplied",
        )

    def test_dependency_with_wrong_architecture_is_not_selected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            main_path = root / "main.macho"
            dependency_path = root / "wrong-architecture.dylib"
            main_path.write_bytes(build_main_fixture())
            dependency_path.write_bytes(
                build_dependency_fixture(cpu_type=0x01000007, cpu_subtype=3)
            )

            report = analyze_chained_fixup_file(
                main_path,
                dependency_paths={IMPORT_INSTALL_NAME: dependency_path},
            )

        selection = report["slices"][0]["dependency_selection"][0]
        self.assertEqual(
            selection["status"],
            "dependency_architecture_slice_not_found",
        )
        self.assertEqual(report["slices"][0]["dependency_images_supplied"], 0)
        self.assertEqual(report["summary"]["unresolved_count"], 1)

    def test_unreadable_explicit_dependency_is_reported_without_guessing(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            main_path = root / "main.macho"
            missing_path = root / "missing.dylib"
            main_path.write_bytes(build_main_fixture())

            report = analyze_chained_fixup_file(
                main_path,
                dependency_paths={IMPORT_INSTALL_NAME: missing_path},
            )

        self.assertEqual(
            report["dependency_inputs"][0]["status"],
            "dependency_file_parse_error",
        )
        self.assertEqual(
            report["slices"][0]["dependency_selection"][0]["status"],
            "dependency_file_parse_error",
        )
        self.assertEqual(report["summary"]["unresolved_count"], 1)

    def test_dependency_alias_not_used_by_root_is_not_selected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            main_path = root / "main.macho"
            dependency_path = root / "libExample.dylib"
            main_path.write_bytes(build_main_fixture())
            dependency_path.write_bytes(build_dependency_fixture())

            report = analyze_chained_fixup_file(
                main_path,
                dependency_paths={"@rpath/not-the-imported-library.dylib": dependency_path},
            )

        self.assertEqual(
            report["slices"][0]["dependency_selection"][0]["status"],
            "dependency_install_name_not_referenced",
        )
        self.assertEqual(report["slices"][0]["dependency_images_supplied"], 0)
        self.assertEqual(report["summary"]["unresolved_count"], 1)

    def test_dependency_mapping_arguments_are_validated(self):
        with tempfile.TemporaryDirectory() as temporary:
            main_path = Path(temporary) / "main.macho"
            main_path.write_bytes(build_main_fixture())

            with self.assertRaises(TypeError):
                analyze_chained_fixup_file(main_path, dependency_paths=["not-a-mapping"])
            with self.assertRaises(ValueError):
                analyze_chained_fixup_file(main_path, dependency_paths={"": main_path})
            with self.assertRaises(ValueError):
                analyze_chained_fixup_file(main_path, dependency_paths={IMPORT_INSTALL_NAME: ""})
            with self.assertRaises(TypeError):
                analyze_chained_fixup_file(main_path, dependency_paths={IMPORT_INSTALL_NAME: object()})


if __name__ == "__main__":
    unittest.main()
