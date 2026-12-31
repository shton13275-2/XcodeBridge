import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("vimage", Path(__file__).resolve().parents[1] / "scripts/xb17_vimage_native.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


class NativeEvidenceTests(unittest.TestCase):
    def test_register_aliases_and_memory_classes(self):
        report = mod.summarize([
            ("movq", "%rdi, %rax"),
            ("movl", "8(%rsi,%rdx,4), %r8d"),
            ("movaps", "%xmm0, -32(%rbp)"),
            ("retq", ""),
        ])
        self.assertEqual(report["argument_register_mentions"], {"rdi": 1, "rsi": 1, "rdx": 1, "r8": 1})
        self.assertEqual(report["argument_register_alias_mentions"]["r8d"], 1)
        self.assertEqual(report["argument_memory_operand_mentions"], {"rsi": 1, "rdx": 1})
        self.assertEqual(report["vector_register_mentions"], {"xmm0": 1})
        self.assertEqual(report["stack_memory_operand_count"], 1)
        self.assertEqual(report["first_control_transfer"], "return")

    def test_does_not_expose_raw_operands_or_continue_after_call(self):
        report = mod.summarize([("movq", "$0xdeadbeef, %rdi"), ("callq", "private_symbol"),
                                ("movq", "%rsi, %rax")])
        self.assertEqual(report["instruction_count"], 2)
        self.assertNotIn("rsi", report["argument_register_mentions"])
        self.assertNotIn("deadbeef", json.dumps(report))
        self.assertNotIn("private_symbol", json.dumps(report))
        self.assertEqual(report["first_control_transfer"], "call")

    def test_cap_and_stop_at_branch(self):
        self.assertEqual(mod.summarize([("nop", "")] * 100)["instruction_count"], mod.LIMIT)
        self.assertEqual(mod.summarize([("jne", "0x100"), ("movq", "%r9, %rax")])["instruction_count"], 1)

    def test_unsupported_host_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp) / "out.json"
            with patch.object(mod.subprocess, "run", side_effect=FileNotFoundError):
                mod.collect(target)
            report = json.loads(target.read_text())
            self.assertEqual(report["status"], "inconclusive")
            self.assertFalse(report["abi_verified"])
            self.assertFalse(report["private_functions_called"])


if __name__ == "__main__":
    unittest.main()
