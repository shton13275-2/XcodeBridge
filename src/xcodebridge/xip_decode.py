"""Bounded streaming decoder for raw XAR Content / PBZX-XZ archives.

This only decodes bytes; filesystem extraction is delegated to libarchive.
It does not authenticate XAR signatures or accept arbitrary archive codecs.
Format references: docs.rs/pbzx/latest/pbzx/format and the public XAR format.
"""
from __future__ import annotations

import lzma
import struct
import xml.etree.ElementTree as ET
import zlib

MIB = 1024 * 1024
MAX_TOC = 64 * MIB
MAX_CHUNK = 64 * MIB
MAX_OUTPUT = 128 * 1024 * MIB
XAR_HEADER = struct.Struct(">4sHHQQI")
PBZX_HEADER = struct.Struct(">4sQ")
CHUNK_HEADER = struct.Struct(">QQ")


def read_exact(stream, length):
    data = stream.read(length)
    if len(data) != length:
        raise ValueError("truncated XIP structure")
    return data


def content_range(stream):
    """Return the unique top-level, uncompressed Content member's byte range."""
    stream.seek(0, 2)
    file_size = stream.tell()
    stream.seek(0)
    magic, header_size, version, packed, unpacked, _ = XAR_HEADER.unpack(
        read_exact(stream, XAR_HEADER.size))
    if (magic != b"xar!" or version != 1 or header_size < XAR_HEADER.size
            or not 0 < packed <= MAX_TOC or not 0 < unpacked <= MAX_TOC
            or header_size + packed > file_size):
        raise ValueError("unsupported or invalid XAR header")
    stream.seek(header_size)
    decoder = zlib.decompressobj()
    try:
        xml = decoder.decompress(read_exact(stream, packed), unpacked + 1)
    except zlib.error as exc:
        raise ValueError("invalid XAR table compression") from exc
    if (len(xml) != unpacked or not decoder.eof or decoder.unused_data
            or decoder.unconsumed_tail):
        raise ValueError("XAR table size mismatch")
    # Only ordinary UTF-8 XML is accepted. No DTD or entity expansions.
    try:
        xml_text = xml.decode("utf-8")
        if "\x00" in xml_text or "<!DOCTYPE" in xml_text or "<!ENTITY" in xml_text:
            raise ValueError("unsupported XAR XML declaration")
        tree = ET.fromstring(xml_text)
    except (UnicodeError, ET.ParseError) as exc:
        raise ValueError("invalid XAR table XML") from exc
    if tree.tag != "xar":
        raise ValueError("missing XAR table root")
    members = [node for node in tree.findall("./toc/file")
               if node.findtext("name") == "Content"]
    if len(members) != 1:
        raise ValueError("expected exactly one XAR Content member")
    data = members[0].find("data")
    if data is None or members[0].findtext("type") not in (None, "file"):
        raise ValueError("invalid XAR Content member")
    encoding = data.find("encoding")
    if encoding is None or encoding.get("style") != "application/octet-stream":
        raise ValueError("unsupported XAR Content encoding")
    try:
        offset = int(data.findtext("offset", ""))
        length = int(data.findtext("length", ""))
        size = int(data.findtext("size", ""))
    except ValueError as exc:
        raise ValueError("invalid XAR Content bounds") from exc
    start = header_size + packed + offset
    if offset < 0 or length < PBZX_HEADER.size or size != length or start + length > file_size:
        raise ValueError("XAR Content out of bounds")
    return start, length


def pbzx_chunks(stream, length, max_output=MAX_OUTPUT):
    """Yield verified raw chunks, never reading past the declared member."""
    remaining = length

    def take(n):
        nonlocal remaining
        if not 0 <= n <= remaining:
            raise ValueError("PBZX chunk exceeds Content bounds")
        data = read_exact(stream, n)
        remaining -= n
        return data

    magic, limit = PBZX_HEADER.unpack(take(PBZX_HEADER.size))
    if magic != b"pbzx" or not 0 < limit <= MAX_CHUNK:
        raise ValueError("unsupported PBZX header or codec")
    total = 0
    while remaining:
        expanded, stored = CHUNK_HEADER.unpack(take(CHUNK_HEADER.size))
        if (not 0 < stored <= expanded <= limit
                or total + expanded > max_output):
            raise ValueError("unsupported PBZX chunk size or expansion limit")
        payload = take(stored)
        if stored == expanded:
            raw = payload
        else:
            try:
                decoder = lzma.LZMADecompressor(format=lzma.FORMAT_XZ, memlimit=256*MIB)
                raw = decoder.decompress(payload, max_length=expanded + 1)
            except lzma.LZMAError as exc:
                raise ValueError("invalid PBZX XZ chunk") from exc
            if len(raw) != expanded or not decoder.eof or decoder.unused_data:
                raise ValueError("PBZX expanded length or stream mismatch")
        total += expanded
        yield raw
    if total == 0:
        raise ValueError("empty PBZX Content")


def xip_chunks(path):
    with path.open("rb") as stream:
        offset, length = content_range(stream)
        stream.seek(offset)
        yield from pbzx_chunks(stream, length)
