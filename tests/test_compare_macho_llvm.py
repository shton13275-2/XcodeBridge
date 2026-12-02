import json
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from scripts.compare_macho_llvm import LLVM_OPTIONS, build_report


class MachOLLVMBundleTests(unittest.TestCase):
    def test_llvm_options_match_supported_inspection_scope(self):
        self.assertEqual(
            LLVM_OPTIONS,
            [
                "--file-header",
                "--sections",
                "--symbols",
                "--macho-segment",
                "--macho-version-min",
            ],
        )
        self.assertNotIn("--macho-target-triple", LLVM_OPTIONS)

    def test_report_captures_parser_and_llvm_results_for_same_file(self):
        header = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 2, 0, 0, 0, 0)
        with tempfile.TemporaryDirectory() as directory:
            sample = Path(directory) / "sample.macho"
            sample.write_bytes(header)
            mocked_runs = [
                {"command": ["llvm-readobj", "--version"], "returncode": 0,
                 "stdout": "LLVM version test", "stderr": ""},
                {"command": ["llvm-readobj", "--file-header"], "returncode": 0,
                 "stdout": "Mach-O header", "stderr": ""},
            ]
            with patch("scripts.compare_macho_llvm.shutil.which", return_value="llvm-readobj"), patch(
                "scripts.compare_macho_llvm._run", side_effect=mocked_runs
            ):
                report = build_report(sample, "llvm-readobj")

        self.assertEqual(report["comparison_status"], "manual-review-required")
        self.assertEqual(report["xcodebridge_parser"]["status"], "success")
        self.assertEqual(report["llvm_readobj"]["inspection"]["returncode"], 0)
        self.assertEqual(report["input"]["size_bytes"], len(header))
        self.assertEqual(len(report["input"]["sha256"]), 64)
        json.dumps(report)

    def test_missing_llvm_is_reported_without_claiming_comparison(self):
        header = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 2, 0, 0, 0, 0)
        with tempfile.TemporaryDirectory() as directory:
            sample = Path(directory) / "sample.macho"
            sample.write_bytes(header)
            with patch("scripts.compare_macho_llvm.shutil.which", return_value=None):
                report = build_report(sample, "missing-llvm-readobj")

        self.assertEqual(report["xcodebridge_parser"]["status"], "success")
        self.assertIn("not found", report["llvm_readobj"]["inspection"]["error"])
        self.assertEqual(report["comparison_status"], "manual-review-required")


if __name__ == "__main__":
    unittest.main()
