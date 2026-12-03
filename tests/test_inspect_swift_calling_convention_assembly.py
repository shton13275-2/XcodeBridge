import tempfile
import unittest
from pathlib import Path
from scripts.inspect_swift_calling_convention_assembly import (
    build_report, extract_function, inspect_assembly,
)

DARWIN = """
_xb5_cc_integer_pair: ## @xb5_cc_integer_pair
    movq %rdi, %rax
    callq $sSwiftPair
    retq
.cfi_endproc
_xb5_cc_mixed_fp: ## @xb5_cc_mixed_fp
    movsd %xmm1, %xmm0
    callq $sSwiftMixed
    retq
.cfi_endproc
_xb5_cc_six_integer: ## @xb5_cc_six_integer
    movq %r9, %rax
    callq $sSwiftSix
    retq
.cfi_endproc
"""

WINDOWS = """
xb5_cc_integer_pair: # @xb5_cc_integer_pair
    movq %rcx, %rax
    callq $sSwiftPair
    retq
.seh_endproc
xb5_cc_mixed_fp: # @xb5_cc_mixed_fp
    movsd %xmm1, %xmm0
    callq $sSwiftMixed
    retq
.seh_endproc
xb5_cc_six_integer: # @xb5_cc_six_integer
    movq %r9, %rax
    callq $sSwiftSix
    retq
.seh_endproc
"""

class CallingConventionAssemblyTests(unittest.TestCase):
    def test_extracts_darwin_and_windows_entrypoint_thunks(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            win, dar = root / "windows.s", root / "darwin.s"
            win.write_text(WINDOWS)
            dar.write_text(DARWIN)
            report = build_report(win, dar, "x86_64-unknown-windows-msvc",
                                  "x86_64-apple-macosx13.0")
        self.assertEqual(len(report["platforms"]["windows"]["functions"]), 3)
        self.assertIn("rcx", report["platforms"]["windows"]["functions"]["xb5_cc_integer_pair"]["register_mentions"])
        self.assertIn("rdi", report["platforms"]["darwin"]["functions"]["xb5_cc_integer_pair"]["register_mentions"])
        self.assertEqual(report["verdict"], "assembly_evidence_captured_no_abi_equivalence_claim")

    def test_rejects_missing_symbol(self):
        assembly = """
main:
 retq
.cfi_endproc
"""
        with self.assertRaisesRegex(ValueError, "label not found"):
            extract_function(assembly, "xb5_cc_integer_pair")

    def test_rejects_thunk_without_call(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "empty.s"
            path.write_text("""
_xb5_cc_integer_pair:
 retq
.cfi_endproc
""")
            with self.assertRaisesRegex(ValueError, "no call instruction"):
                inspect_assembly(path, "darwin", "x86_64-apple-macosx13.0")

if __name__ == "__main__":
    unittest.main()
