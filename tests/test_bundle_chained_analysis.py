import sys
import tempfile
import unittest
from pathlib import Path

from xcodebridge.bundle_analysis import analyze_bundle

sys.path.insert(0, str(Path(__file__).parent / "xb9"))
import generate_macho_chained_bind_dependency_fixtures as fixtures
from generate_macho_chained_bind_dependency_fixtures import (
    DEPENDENCY_ID_NAME,
    EXPORTED_SYMBOL,
    FACADE_ID_NAME,
    PROVIDER_EXPORTED_SYMBOL,
    PROVIDER_ID_NAME,
    build_dependency_fixture,
    build_main_fixture,
    build_reexport_provider_fixture,
)


def build_bundle_reexport_facade_fixture():
    trie = fixtures.build_reexport_export_trie(
        EXPORTED_SYMBOL,
        PROVIDER_EXPORTED_SYMBOL,
    )
    commands = (
        fixtures._segment_command(
            b"__TEXT", fixtures.IMAGE_BASE + 0x200000,
            fixtures.TEXT_FILE_SIZE, 0, fixtures.TEXT_FILE_SIZE, 5, 5,
        )
        + fixtures._dylib_command(fixtures.LC_ID_DYLIB, FACADE_ID_NAME)
        + fixtures._dylib_command(fixtures.LC_LOAD_DYLIB, PROVIDER_ID_NAME)
        + fixtures.LINKEDIT_COMMAND.pack(
            fixtures.LC_DYLD_EXPORTS_TRIE,
            fixtures.LINKEDIT_COMMAND.size,
            fixtures.EXPORT_TRIE_FILE_OFFSET,
            len(trie),
        )
    )
    header = fixtures.HEADER.pack(
        fixtures.MH_MAGIC_64,
        fixtures.CPU_TYPE_ARM64,
        fixtures.CPU_SUBTYPE_ARM64_ALL,
        fixtures.MH_DYLIB,
        4,
        len(commands),
        0,
        0,
    )
    image = bytearray(fixtures.EXPORT_TRIE_FILE_OFFSET + len(trie))
    image[:len(header + commands)] = header + commands
    image[fixtures.EXPORT_TRIE_FILE_OFFSET:] = trie
    return bytes(image)


class BundleChainedFixupIntegrationTests(unittest.TestCase):
    def test_bundle_dependency_graph_supplies_chained_fixup_provider(self):
        with tempfile.TemporaryDirectory() as temporary:
            bundle = Path(temporary) / "Xcode.app"
            root_path = bundle / "Contents" / "MacOS" / "Tool"
            dependency_path = bundle / "Contents" / "Frameworks" / "libExample.dylib"
            root_path.parent.mkdir(parents=True)
            dependency_path.parent.mkdir(parents=True)
            root_path.write_bytes(build_main_fixture(install_name=DEPENDENCY_ID_NAME))
            dependency_path.write_bytes(build_dependency_fixture())

            report = analyze_bundle(
                bundle,
                chained_roots=["Contents/MacOS/Tool"],
            )

        chained = report["chained_fixup_analysis"]
        self.assertEqual(report["status"], "complete")
        self.assertEqual(chained["status"], "complete")
        self.assertEqual(chained["summary"]["roots_requested"], 1)
        self.assertEqual(chained["summary"]["roots_analyzed"], 1)
        self.assertEqual(chained["summary"]["dependency_files_mapped"], 1)
        self.assertEqual(chained["summary"]["ready_count"], 1)
        self.assertEqual(chained["summary"]["unresolved_count"], 0)

        root_report = chained["roots"][0]
        self.assertEqual(root_report["root_path"], "Contents/MacOS/Tool")
        self.assertEqual(
            root_report["dependency_paths"][0]["status"],
            "mapped_from_resolved_bundle_edge",
        )
        entry = root_report["analysis"]["slices"][0]["analysis"]["entries"][0]
        self.assertEqual(entry["status"], "bind_metadata_ready")
        resolution = entry["plan_entry"]["symbol_resolution"]
        self.assertEqual(resolution["status"], "resolved_export_metadata")
        self.assertEqual(resolution["symbol_name"], EXPORTED_SYMBOL.decode("ascii"))
        self.assertFalse(root_report["analysis"]["execution_boundary"]["image_loaded"])
        self.assertFalse(root_report["analysis"]["execution_boundary"]["fixups_applied"])

    def test_bundle_graph_walks_transitive_reexport_provider(self):
        with tempfile.TemporaryDirectory() as temporary:
            bundle = Path(temporary) / "Xcode.app"
            root_path = bundle / "Contents" / "MacOS" / "Tool"
            facade_path = bundle / "Contents" / "Frameworks" / "libFacade.dylib"
            provider_path = bundle / "Contents" / "Frameworks" / "libProvider.dylib"
            root_path.parent.mkdir(parents=True)
            facade_path.parent.mkdir(parents=True)
            root_path.write_bytes(build_main_fixture(install_name=FACADE_ID_NAME))
            facade_path.write_bytes(build_bundle_reexport_facade_fixture())
            provider_path.write_bytes(build_reexport_provider_fixture())

            report = analyze_bundle(
                bundle,
                chained_roots=["Contents/MacOS/Tool"],
            )

        chained = report["chained_fixup_analysis"]
        self.assertEqual(report["status"], "complete")
        self.assertEqual(chained["status"], "complete")
        self.assertEqual(chained["summary"]["dependency_files_mapped"], 2)
        self.assertEqual(chained["summary"]["ready_count"], 1)
        self.assertEqual(chained["summary"]["unresolved_count"], 0)
        root_report = chained["roots"][0]
        self.assertEqual(root_report["dependency_graph_gaps"], [])
        statuses = {
            item["install_name"]: item["status"]
            for item in root_report["dependency_paths"]
        }
        self.assertEqual(statuses[FACADE_ID_NAME], "mapped_from_resolved_bundle_edge")
        self.assertEqual(statuses[PROVIDER_ID_NAME], "mapped_from_resolved_bundle_edge")
        entry = root_report["analysis"]["slices"][0]["analysis"]["entries"][0]
        resolution = entry["plan_entry"]["symbol_resolution"]
        self.assertEqual(resolution["status"], "resolved_export_metadata")
        self.assertEqual(resolution["provider"], PROVIDER_ID_NAME)
        self.assertEqual(len(resolution["reexport_chain"]), 1)

    def test_unresolved_bundle_edge_is_not_guessed_as_a_provider(self):
        with tempfile.TemporaryDirectory() as temporary:
            bundle = Path(temporary) / "Xcode.app"
            root_path = bundle / "Contents" / "MacOS" / "Tool"
            root_path.parent.mkdir(parents=True)
            root_path.write_bytes(build_main_fixture(install_name=DEPENDENCY_ID_NAME))

            report = analyze_bundle(
                bundle,
                chained_roots=["Contents/MacOS/Tool"],
            )

        chained = report["chained_fixup_analysis"]
        self.assertEqual(report["status"], "partial")
        self.assertEqual(chained["status"], "partial")
        root_report = chained["roots"][0]
        self.assertEqual(root_report["dependency_graph_gaps"][0]["resolution"], "unresolved")
        self.assertEqual(root_report["analysis"]["summary"]["unresolved_count"], 1)
        self.assertEqual(
            root_report["analysis"]["slices"][0]["dependency_selection"][0]["status"],
            "dependency_file_not_supplied",
        )

    def test_chained_root_must_be_selected_from_inside_the_bundle(self):
        with tempfile.TemporaryDirectory() as temporary:
            base = Path(temporary)
            bundle = base / "Xcode.app"
            outside = base / "outside.macho"
            root_path = bundle / "Contents" / "MacOS" / "Tool"
            root_path.parent.mkdir(parents=True)
            root_path.write_bytes(build_main_fixture())
            outside.write_bytes(build_main_fixture())

            with self.assertRaisesRegex(ValueError, "inside the bundle"):
                analyze_bundle(bundle, chained_roots=[outside])

    def test_chained_root_must_be_discovered_and_selected_as_macho(self):
        with tempfile.TemporaryDirectory() as temporary:
            bundle = Path(temporary) / "Xcode.app"
            text_file = bundle / "Contents" / "readme.txt"
            text_file.parent.mkdir(parents=True)
            text_file.write_text("not a Mach-O image", encoding="utf-8")

            with self.assertRaisesRegex(ValueError, "not a selected Mach-O"):
                analyze_bundle(bundle, chained_roots=["Contents/readme.txt"])

    def test_duplicate_chained_roots_are_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            bundle = Path(temporary) / "Xcode.app"
            root_path = bundle / "Contents" / "MacOS" / "Tool"
            root_path.parent.mkdir(parents=True)
            root_path.write_bytes(build_main_fixture())

            with self.assertRaisesRegex(ValueError, "duplicate chained root"):
                analyze_bundle(
                    bundle,
                    chained_roots=["Contents/MacOS/Tool", root_path],
                )


if __name__ == "__main__":
    unittest.main()
