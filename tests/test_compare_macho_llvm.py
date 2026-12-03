import json
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from scripts.compare_macho_llvm import (
    LLVM_OPTIONS, _parse_llvm_output, build_report, compare_metadata,
)
from xcodebridge.macho import parse_macho
from dataclasses import asdict


EMPTY_THIN_OUTPUT = """MachHeader {
  CpuType: X86-64 (0x1000007)
  CpuSubType: CPU_SUBTYPE_X86_64_ALL (0x3)
  FileType: Executable (0x2)
}
Sections [
]
Symbols [
]
"""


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


    def test_empty_llvm_segment_name_does_not_capture_following_size(self):
        output = """Segment {
  Cmd: LC_SEGMENT_64
  Name:
  Size: 872
  vmaddr: 0x0
  vmsize: 0x330
  fileoff: 1032
  filesize: 816
  maxprot: rwx
  initprot: rwx
  nsects: 10
  flags: 0x0
}
"""
        parsed = _parse_llvm_output(output)
        self.assertEqual(
            parsed["segments"],
            [{
                "name": "",
                "vm_address": 0,
                "vm_size": 0x330,
                "file_offset": 1032,
                "file_size": 816,
            }],
        )

    def test_automatic_comparison_matches_empty_thin_header(self):
        header = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 2, 0, 0, 0, 0)
        comparison = compare_metadata(asdict(parse_macho(header)), EMPTY_THIN_OUTPUT)

        self.assertEqual(comparison["fields"]["header"]["status"], "matched", comparison["fields"]["header"])
        self.assertEqual(comparison["fields"]["sections"]["status"], "matched")
        self.assertEqual(comparison["fields"]["symbols"]["status"], "matched")
        self.assertEqual(comparison["fields"]["segments"]["status"], "matched")
        self.assertEqual(comparison["status"], "partial")
        self.assertEqual(comparison["fields"]["build_version"]["status"], "unsupported")

    def test_header_mismatch_is_detected(self):
        header = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 2, 0, 0, 0, 0)
        different_header = EMPTY_THIN_OUTPUT.replace("0x1000007", "0x100000C")
        comparison = compare_metadata(asdict(parse_macho(header)), different_header)
        self.assertEqual(comparison["fields"]["header"]["status"], "mismatch")
        self.assertEqual(comparison["status"], "mismatch")

    def test_report_captures_automatic_comparison_for_same_file(self):
        header = struct.pack("<IiiIIIII", 0xFEEDFACF, 0x01000007, 3, 2, 0, 0, 0, 0)
        with tempfile.TemporaryDirectory() as directory:
            sample = Path(directory) / "sample.macho"
            sample.write_bytes(header)
            mocked_runs = [
                {"command": ["llvm-readobj", "--version"], "returncode": 0,
                 "stdout": "LLVM version test", "stderr": ""},
                {"command": ["llvm-readobj", *LLVM_OPTIONS, str(sample.resolve())],
                 "returncode": 0, "stdout": EMPTY_THIN_OUTPUT, "stderr": ""},
            ]
            with patch("scripts.compare_macho_llvm.shutil.which", return_value="llvm-readobj"), patch(
                "scripts.compare_macho_llvm._run", side_effect=mocked_runs
            ):
                report = build_report(sample, "llvm-readobj")

        self.assertEqual(report["comparison_status"], "partial")
        self.assertEqual(report["field_comparison"]["fields"]["header"]["status"], "matched")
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
        self.assertEqual(report["comparison_status"], "not-run")


if __name__ == "__main__":
    unittest.main()
