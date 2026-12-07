import unittest
from unittest.mock import patch

from xcodebridge.fixup_analysis import analyze_chained_fixups
from xcodebridge.macho import ThinImage


def make_image():
    return ThinImage(
        format="Mach-O 64-bit",
        endian="little",
        cpu_type=0x0100000C,
        cpu_subtype=0,
        file_type=6,
        file_type_name="MH_DYLIB",
        command_count=0,
        command_bytes=0,
        flags=0,
        reserved=0,
        commands=[],
        segments=[],
        symbols=[],
        dylibs=[],
        rpaths=[],
        build_version=None,
    )


class ChainedFixupAnalysisTests(unittest.TestCase):
    def test_combines_bind_and_rebase_results_by_entry_index(self):
        plan = {"entries": [
            {"kind": "bind", "status": "symbol_metadata_available",
             "symbol_metadata_available": True},
            {"kind": "rebase", "status": "rebase_metadata_only"},
        ]}
        locations = {"mappings": [
            {"entry_index": 0, "status": "mapped_image_relative_metadata"},
            {"entry_index": 1, "status": "mapped_image_relative_metadata"},
        ]}
        binds = {"entries": [
            {"entry_index": 0, "status": "combined_addend_available",
             "combined_addend": 7},
            {"entry_index": 1, "status": "not_a_bind_entry"},
        ]}
        rebases = {"entries": [
            {"entry_index": 0, "status": "not_a_rebase_entry"},
            {"entry_index": 1,
             "status": "image_relative_target_metadata_available",
             "image_relative_vm_offset": 0x1234},
        ]}
        with (
            patch("xcodebridge.fixup_analysis.map_chained_fixup_locations",
                  return_value=locations),
            patch("xcodebridge.fixup_analysis.calculate_chained_bind_addends",
                  return_value=binds),
            patch("xcodebridge.fixup_analysis.calculate_chained_rebase_targets",
                  return_value=rebases),
        ):
            report = analyze_chained_fixups(make_image(), plan)

        self.assertEqual(
            [entry["status"] for entry in report["entries"]],
            ["bind_metadata_ready", "rebase_metadata_ready"],
        )
        self.assertEqual(report["entries"][0]["bind_addend"]["combined_addend"], 7)
        self.assertEqual(
            report["entries"][1]["rebase_target"]["image_relative_vm_offset"],
            0x1234,
        )
        self.assertEqual(report["ready_count"], 2)
        self.assertFalse(report["fixups_applied"])
        self.assertFalse(report["memory_modified"])

    def test_keeps_symbol_resolution_unavailable_distinct_from_addend_success(self):
        plan = {"entries": [
            {"kind": "bind", "status": "symbol_missing",
             "symbol_metadata_available": False},
        ]}
        locations = {"mappings": [
            {"entry_index": 0, "status": "mapped_image_relative_metadata"},
        ]}
        binds = {"entries": [
            {"entry_index": 0, "status": "combined_addend_available",
             "combined_addend": 3},
        ]}
        with (
            patch("xcodebridge.fixup_analysis.map_chained_fixup_locations",
                  return_value=locations),
            patch("xcodebridge.fixup_analysis.calculate_chained_bind_addends",
                  return_value=binds),
            patch("xcodebridge.fixup_analysis.calculate_chained_rebase_targets",
                  return_value={"entries": []}),
        ):
            report = analyze_chained_fixups(make_image(), plan)

        self.assertEqual(report["entries"][0]["status"], "symbol_metadata_unavailable")
        self.assertEqual(report["unresolved_count"], 1)
        self.assertEqual(report["entries"][0]["bind_addend"]["combined_addend"], 3)

    def test_location_failure_takes_precedence_over_value_success(self):
        plan = {"entries": [{"kind": "rebase"}]}
        with (
            patch("xcodebridge.fixup_analysis.map_chained_fixup_locations",
                  return_value={"mappings": [
                      {"entry_index": 0, "status": "file_offset_mismatch"},
                  ]}),
            patch("xcodebridge.fixup_analysis.calculate_chained_bind_addends",
                  return_value={"entries": []}),
            patch("xcodebridge.fixup_analysis.calculate_chained_rebase_targets",
                  return_value={"entries": [
                      {"entry_index": 0,
                       "status": "image_relative_target_metadata_available"},
                  ]}),
        ):
            report = analyze_chained_fixups(make_image(), plan)

        self.assertEqual(report["entries"][0]["status"], "location_file_offset_mismatch")
        self.assertEqual(report["invalid_count"], 1)

    def test_reports_unsupported_stages_and_non_dictionary_entries(self):
        plan = {"entries": [
            {"kind": "bind"},
            None,
        ]}
        locations = {"mappings": [
            {"entry_index": 0, "status": "mapped_image_relative_metadata"},
        ]}
        binds = {"entries": [
            {"entry_index": 0, "status": "unsupported_bind_pointer_format"},
        ]}
        with (
            patch("xcodebridge.fixup_analysis.map_chained_fixup_locations",
                  return_value=locations),
            patch("xcodebridge.fixup_analysis.calculate_chained_bind_addends",
                  return_value=binds),
            patch("xcodebridge.fixup_analysis.calculate_chained_rebase_targets",
                  return_value={"entries": []}),
        ):
            report = analyze_chained_fixups(make_image(), plan)

        self.assertEqual(
            [entry["status"] for entry in report["entries"]],
            ["unsupported_bind_pointer_format", "entry_metadata_invalid"],
        )
        self.assertEqual(report["unsupported_count"], 1)
        self.assertEqual(report["invalid_count"], 1)

    def test_rejects_invalid_inputs(self):
        with self.assertRaises(TypeError):
            analyze_chained_fixups(object(), {"entries": []})
        with self.assertRaises(TypeError):
            analyze_chained_fixups(make_image(), object())
        with self.assertRaises(ValueError):
            analyze_chained_fixups(make_image(), {})


if __name__ == "__main__":
    unittest.main()
