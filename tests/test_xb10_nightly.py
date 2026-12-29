import hashlib
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("nightly", ROOT / "scripts/xb10_nightly.py")
nightly = importlib.util.module_from_spec(spec)
spec.loader.exec_module(nightly)


class NightlyTests(unittest.TestCase):
    def test_pin(self):
        lock = nightly.load_lock(ROOT / "config/darling-nightly.json")
        self.assertEqual(set(lock["archives"]), {"macho", "host-x86_64"})
        self.assertTrue(nightly.archive_name(lock, "macho").endswith("-macho.tar.xz"))

    def test_verify_both_size_and_hash(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "archive"
            p.write_bytes(b"abc")
            entry = {"size": 3, "sha256": hashlib.sha256(b"abc").hexdigest()}
            nightly.verify(p, entry)
            p.write_bytes(b"abd")
            with self.assertRaisesRegex(ValueError, "SHA-256"):
                nightly.verify(p, entry)
            p.write_bytes(b"ab")
            with self.assertRaisesRegex(ValueError, "size"):
                nightly.verify(p, entry)

    def test_bad_lock_rejected(self):
        lock = json.loads((ROOT / "config/darling-nightly.json").read_text())
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "lock.json"
            for change in ("../2026", "2026-12-28"):
                lock["date"] = change
                p.write_text(json.dumps(lock))
                with self.assertRaises(ValueError):
                    nightly.load_lock(p)


if __name__ == "__main__":
    unittest.main()
