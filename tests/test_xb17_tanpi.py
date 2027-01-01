import importlib.util
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
try:
    import xb17_tanpi_candidate as m
finally:
    sys.path.pop(0)


class TanpiTests(unittest.TestCase):
    def test_provider_version_and_reexport(self):
        report = """Load command 0
          cmd LC_ID_DYLIB
         name /usr/lib/system/libsystem_m.dylib (offset 24)
      current version 3186.7.0
compatibility version 1.0.0
Load command 1
          cmd LC_REEXPORT_DYLIB
         name /usr/lib/system/xb17math.dylib (offset 24)
"""
        self.assertEqual(m.provider_version(report), ["3186.7.0", "1.0.0"])
        self.assertEqual([m.name(s) for s in m.commands(report, "LC_REEXPORT_DYLIB")], [m.ALIAS])
        with self.assertRaises(ValueError):
            m.provider_version(report.replace(m.MATH, "/wrong.dylib"))

    def test_stock_exports_gate(self):
        good = "\n".join("0000 T " + name for name in m.SCALAR_IMPORTS)
        m.verify_stock_exports(good)
        with self.assertRaises(ValueError):
            m.verify_stock_exports(good + "\n0000 T __simd_pow_f4")
        with self.assertRaises(ValueError):
            m.verify_stock_exports("0000 T _sinf")

    @unittest.skipUnless(platform.machine().lower() in ("x86_64", "amd64")
                         and os.name == "posix" and shutil.which("cc"),
                         "native x86_64 C compiler required")
    def test_native_numerical_contract(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d) / "probe"
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-fno-builtin", "-DXB17_HOST", str(m.SOURCE), str(m.PROBE),
                            "-lm", "-o", str(out)], check=True, timeout=30)
            result = subprocess.run([str(out)], check=True, capture_output=True, timeout=10)
            self.assertIn(b"XB17_TANPI_NUMERICAL_AND_ORIGINAL_MATH_OK", result.stdout)
            self.assertIn(b"XB17_SIMD_MATH_F4_NUMERICAL_OK", result.stdout)
