import json
import tempfile
import unittest
from pathlib import Path
from scripts.compare_swift_abi_behavior import build_report, validate_probe

def probe():
    return {
        "schema_version": 1,
        "pointer_width_bits": 64,
        "layout": {"Int64": {"size": 8, "alignment": 8, "stride": 8},
                   "Record": {"size": 16, "alignment": 8, "stride": 16, "value_offset": 0}},
        "results": {"integer_call": -12, "float_call": 3.25, "c_to_swift": 42, "swift_to_c": 42},
        "checks": {"integer_call": True, "float_call": True, "c_to_swift": True, "swift_to_c": True},
    }

class SwiftABIBehaviorTests(unittest.TestCase):
    def write_inputs(self, root: Path, windows: dict, darwin: dict):
        win, dar = root / "windows", root / "darwin"
        win.mkdir(); dar.mkdir()
        (win / "swift-abi-behavior.json").write_text(json.dumps(windows))
        (dar / "swift-abi-behavior.json").write_text(json.dumps(darwin))
        (win / "swift-target-info.json").write_text(json.dumps({"target": {"arch": "x86_64"}}))
        (dar / "swift-target-info.json").write_text(json.dumps({"target": {"arch": "x86_64"}}))
        (win / "swift-compiler-version.txt").write_text("Swift 6.4.3")
        (dar / "swift-compiler-version.txt").write_text("Swift 6.3.3")
        return win, dar

    def test_reports_matching_layout_and_runtime_evidence(self):
        with tempfile.TemporaryDirectory() as tmp:
            win, dar = self.write_inputs(Path(tmp), probe(), probe())
            report = build_report(win, dar)
        self.assertTrue(report["toolchains"]["architectures_match"])
        self.assertTrue(report["layout_comparison"]["all_layout_fields_match"])
        self.assertTrue(report["all_runtime_results_match"])
        self.assertTrue(report["c_interop"]["both_platform_checks_passed"])
        self.assertEqual(report["verdict"], "runtime_probe_passed_no_abi_equivalence_claim")

    def test_reports_layout_difference_without_failing_probe(self):
        windows, darwin = probe(), probe()
        darwin["layout"]["Record"]["size"] = 24
        with tempfile.TemporaryDirectory() as tmp:
            win, dar = self.write_inputs(Path(tmp), windows, darwin)
            report = build_report(win, dar)
        self.assertFalse(report["layout_comparison"]["all_layout_fields_match"])
        self.assertFalse(report["layout_comparison"]["types"]["Record"]["equal"])

    def test_rejects_failed_runtime_assertion(self):
        bad = probe()
        bad["checks"]["c_to_swift"] = False
        with self.assertRaisesRegex(ValueError, "c_to_swift"):
            validate_probe("Windows", bad)

    def test_rejects_missing_probe_fields(self):
        with self.assertRaisesRegex(ValueError, "missing results"):
            validate_probe("Darwin", {"schema_version": 1, "pointer_width_bits": 64, "layout": {}, "checks": {"ok": True}})

if __name__ == "__main__":
    unittest.main()
