import importlib.util
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

scripts = Path(__file__).resolve().parents[1] / "scripts"
sys.path.insert(0, str(scripts))
try:
    import xb17_vimage_inprocess as m
finally:
    sys.path.pop(0)


class InProcessEvidenceTests(unittest.TestCase):
    def test_private_records_strict(self):
        text = "control\tobserved\t90c3\nvImageDecodeVectorHalf\tlookup_failed\nvImageEncodeVectorHalf\tentry_identity_unavailable\n"
        r = m.private_records(text)
        self.assertEqual(r["control"], ("observed", b"\x90\xc3"))
        for bad in (text + "control\tlookup_failed\n", text.replace("90c3", "00" * 97), text.replace("90c3", "x"), "control\tlookup_failed"):
            with self.assertRaises(ValueError):
                m.private_records(bad)

    def test_summary_only_and_branch_boundary(self):
        r = m.operand_summary("0000000000000000 movq 8(%rdi), %rax\n"
                              "0000000000000004 jmpq 0xdeadbeef\n"
                              "0000000000000008 movq %rsi, %rax\n")
        self.assertEqual(r["status"], "observed")
        self.assertEqual(r["argument_memory_operand_mentions"], {"rdi": 1})
        self.assertFalse(r["symbol_end_known"])
        self.assertNotIn("deadbeef", json.dumps(r))
        self.assertNotIn("rsi", r["argument_register_mentions"])

    def test_unavailable_native_tool(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "evidence.json"
            with patch.object(m, "run", side_effect=FileNotFoundError):
                m.collect(path)
            r = json.loads(path.read_text())
            self.assertEqual(r["status"], "inconclusive")
            self.assertFalse(r["abi_verified"])
            self.assertFalse(r["private_functions_called"])
