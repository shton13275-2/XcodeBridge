import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("candidate", Path(__file__).resolve().parents[1] / "scripts/xb17_dsyev_candidate.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

class DylibIDTests(unittest.TestCase):
    def test_preserve_unknown_command_and_payload(self):
        old = mod.ACCELERATE.encode() + b"\0"
        length = (24 + len(old) + 7) & ~7
        ident = struct.pack("<6I", 13, length, 24, 0, 0, 0) + old.ljust(length-24, b"\0")
        split = struct.pack("<4I", 0x1e, 16, 0, 0)
        header = struct.pack("<8I", 0xfeedfacf, 0x01000007, 3, 6, 2, len(ident)+len(split), 0, 0)
        raw = header + split + ident + b"PAYLOAD"
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "test.dylib"
            p.write_bytes(raw)
            with self.assertRaises(ValueError):
                mod.rewrite_dylib_id(p, "/wrong", mod.STOCK_ALIAS)
            self.assertEqual(p.read_bytes(), raw)
            mod.rewrite_dylib_id(p, mod.ACCELERATE, mod.STOCK_ALIAS)
            expected = raw.replace(old, (mod.STOCK_ALIAS.encode()+b"\0").ljust(len(old), b"\0"))
            self.assertEqual(p.read_bytes(), expected)
