"""Synthetic XIP fixture coverage; no Apple archive or bytes are used."""
import hashlib
import io
import lzma
from pathlib import Path
import plistlib
import shutil
import stat
import struct
import tempfile
import unittest
import zlib
from unittest.mock import patch

from xcodebridge import xcode_setup, xip_decode


def pbzx(blocks, limit=65536):
    out = bytearray(struct.pack(">4sQ", b"pbzx", limit))
    for raw, compressed in blocks:
        stored = lzma.compress(raw) if compressed else raw
        assert len(stored) <= len(raw)
        out.extend(struct.pack(">QQ", len(raw), len(stored)))
        out.extend(stored)
    return bytes(out)


def xar(payload, offset=5, extra="", header_size=28):
    xml = (f'<xar><toc><file><name>Content</name><type>file</type>'
           f'<data><offset>{offset}</offset><length>{len(payload)}</length>'
           f'<size>{len(payload)}</size><encoding style="application/octet-stream"/>'
           f'</data></file>{extra}</toc></xar>').encode()
    packed = zlib.compress(xml)
    header = struct.pack(">4sHHQQI", b"xar!", header_size, 1, len(packed), len(xml), 0)
    return header + bytes(header_size-28) + packed + bytes(offset) + payload


def cpio_entry(name, data, mode, inode):
    """Produce a newc record with NUL-terminated name and 4-byte alignment."""
    name = name.encode() + b"\0"
    fields = [inode, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(name), 0]
    record = b"070701" + b"".join(f"{v:08x}".encode() for v in fields) + name
    record += bytes((-len(record)) % 4)
    record += data + bytes((-len(data)) % 4)
    return record


def synthetic_app():
    info = plistlib.dumps({"CFBundleIdentifier": "com.apple.dt.Xcode",
                           "CFBundleExecutable": "Xcode", "CFBundleShortVersionString": "26.6"})
    entry = struct.pack("<8I", 0xfeedfacf, 0x01000007, 3, 2, 0, 0, 0, 0)
    contents = [
        ("Xcode.app", b"", stat.S_IFDIR | 0o755),
        ("Xcode.app/Contents", b"", stat.S_IFDIR | 0o755),
        ("Xcode.app/Contents/MacOS", b"", stat.S_IFDIR | 0o755),
        ("Xcode.app/Contents/Info.plist", info, stat.S_IFREG | 0o644),
        ("Xcode.app/Contents/MacOS/Xcode", entry, stat.S_IFREG | 0o755),
        ("Xcode.app/Contents/entry-link", b"MacOS/Xcode", stat.S_IFLNK | 0o777),
        ("TRAILER!!!", b"", 0)]
    return b"".join(cpio_entry(name, data, mode, i)
                    for i, (name, data, mode) in enumerate(contents, 1))


class XipDecodeTests(unittest.TestCase):
    def test_xar_offset_and_mixed_chunks(self):
        blocks = [(b"A" * 8192, True), (bytes(range(256)), False)]
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "fixture.xip"
            path.write_bytes(xar(pbzx(blocks), header_size=32))
            self.assertEqual(list(xip_decode.xip_chunks(path)), [b for b, _ in blocks])

    def test_content_truncated_and_duplicate(self):
        payload = pbzx([(b"A" * 4096, True)])
        duplicate = "<file><name>Content</name></file>"
        for raw in (xar(payload)[:-1], xar(payload, extra=duplicate)):
            with self.assertRaises(ValueError):
                xip_decode.content_range(io.BytesIO(raw))

    def test_invalid_pbzx_sizes_and_trailing_data(self):
        valid = pbzx([(b"B" * 1024, True)])
        for raw in (valid[:-1], valid + b"X",
                    struct.pack(">4sQQQ", b"pbzx", 16, 32, 1) + b"X",
                    struct.pack(">4sQQQ", b"pbzx", 16, 8, 7) + b"broken!"):
            with self.assertRaises(ValueError):
                list(xip_decode.pbzx_chunks(io.BytesIO(raw), len(raw)))
        with self.assertRaises(ValueError):
            list(xip_decode.pbzx_chunks(io.BytesIO(valid), len(valid), max_output=100))

    def test_decompression_length_mismatch(self):
        compressed = lzma.compress(b"Z" * 4096)
        raw = struct.pack(">4sQQQ", b"pbzx", 65536, 2048, len(compressed)) + compressed
        with self.assertRaisesRegex(ValueError, "length"):
            list(xip_decode.pbzx_chunks(io.BytesIO(raw), len(raw)))

    def test_real_synthetic_cpio_bytes(self):
        cpio = synthetic_app()
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "fixture.xip"
            path.write_bytes(xar(pbzx([(cpio, True)])))
            self.assertEqual(b"".join(xip_decode.xip_chunks(path)), cpio)

    @unittest.skipUnless(shutil.which("bsdtar"), "requires libarchive-tools")
    def test_real_linux_extraction_pipeline(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            archive = root / "fixture.xip"
            raw = xar(pbzx([(synthetic_app(), True)]))
            archive.write_bytes(raw)
            with patch.object(xcode_setup.sys, "platform", "linux"):
                report = xcode_setup.extract_archive(archive, root, hashlib.sha256(raw).hexdigest(),
                                                    version="26.6")
            app = Path(report["bundle"])
            self.assertTrue((app / "Contents/MacOS/Xcode").stat().st_mode & stat.S_IXUSR)
            self.assertEqual((app / "Contents/entry-link").readlink(), Path("MacOS/Xcode"))
            self.assertFalse(list(root.glob(".xcode-stage-*")))

    @unittest.skipUnless(shutil.which("bsdtar"), "requires libarchive-tools")
    def test_real_extractor_rejects_parent_traversal(self):
        cpio = cpio_entry("../escape", b"no", stat.S_IFREG | 0o644, 1)
        cpio += cpio_entry("TRAILER!!!", b"", 0, 2)
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            archive = root / "fixture.xip"
            raw = xar(pbzx([(cpio, False)]))
            archive.write_bytes(raw)
            with patch.object(xcode_setup.sys, "platform", "linux"):
                with self.assertRaises(ValueError):
                    xcode_setup.extract_archive(archive, root, hashlib.sha256(raw).hexdigest())
            self.assertFalse((root / "escape").exists())
            self.assertFalse(list(root.glob(".xcode-stage-*")))


if __name__ == "__main__":
    unittest.main()
