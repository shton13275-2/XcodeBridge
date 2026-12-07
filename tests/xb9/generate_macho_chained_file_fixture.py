#!/usr/bin/env python3
"""Generate a small on-disk Mach-O fixture with one chained rebase pointer."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

MH_MAGIC_64 = 0xFEEDFACF
CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64_ALL = 0
MH_DYLIB = 6
LC_SEGMENT_64 = 0x19
LC_DYLD_CHAINED_FIXUPS = 0x80000034
PAGE_SIZE = 0x1000
SEGMENT_FILE_OFFSET = 0x100
SEGMENT_VM_ADDRESS = 0x100000000
PAGE_START = 0x10
CHAINED_FIXUPS_FILE_OFFSET = 0x1100
POINTER_FORMAT = 6  # DYLD_CHAINED_PTR_64_OFFSET
POINTER_TARGET_OFFSET = 0x123

HEADER = struct.Struct("<IiiIIIII")
SEGMENT = struct.Struct("<II16sQQQQIIII")
FIXUPS_COMMAND = struct.Struct("<IIII")


def build_payload() -> bytes:
    """Build a v0 starts-in-image payload with one segment and one page start."""
    payload = bytearray(struct.pack(
        "<7I",
        0,   # fixups_version
        28,  # starts_offset
        60,  # imports_offset (empty import table)
        60,  # symbols_offset (empty symbol pool)
        0,   # imports_count
        1,   # DYLD_CHAINED_IMPORT
        0,   # uncompressed symbol pool
    ))
    payload += struct.pack("<II", 1, 8)  # one segment; starts record at +8
    payload += struct.pack(
        "<IHHQIH",
        24, PAGE_SIZE, POINTER_FORMAT, 0, 0, 1,
    )
    payload += struct.pack("<H", PAGE_START)
    payload += b"\0"  # keep the empty symbols-pool offset inside the payload
    return bytes(payload)


def build_fixture(*, include_chained_fixups: bool = True) -> bytes:
    """Create a complete thin ARM64 Mach-O file without an Apple SDK."""
    payload = build_payload()
    segment_command = SEGMENT.pack(
        LC_SEGMENT_64,
        SEGMENT.size,
        b"__DATA".ljust(16, b"\0"),
        SEGMENT_VM_ADDRESS,
        PAGE_SIZE,
        SEGMENT_FILE_OFFSET,
        PAGE_SIZE,
        7,
        3,
        0,
        0,
    )
    commands = segment_command
    command_count = 1
    if include_chained_fixups:
        commands += FIXUPS_COMMAND.pack(
            LC_DYLD_CHAINED_FIXUPS,
            FIXUPS_COMMAND.size,
            CHAINED_FIXUPS_FILE_OFFSET,
            len(payload),
        )
        command_count += 1

    header = HEADER.pack(
        MH_MAGIC_64,
        CPU_TYPE_ARM64,
        CPU_SUBTYPE_ARM64_ALL,
        MH_DYLIB,
        command_count,
        len(commands),
        0,
        0,
    )
    image = bytearray(CHAINED_FIXUPS_FILE_OFFSET + len(payload))
    image[:len(header + commands)] = header + commands
    struct.pack_into("<Q", image, SEGMENT_FILE_OFFSET + PAGE_START, POINTER_TARGET_OFFSET)
    if include_chained_fixups:
        image[CHAINED_FIXUPS_FILE_OFFSET:] = payload
    return bytes(image)


def write_fixtures(output_dir: Path) -> dict:
    output_dir.mkdir(parents=True, exist_ok=True)
    data = build_fixture()
    filename = "chained-rebase-arm64.macho"
    (output_dir / filename).write_bytes(data)
    manifest = {
        "schema_version": 1,
        "fixture_kind": "synthetic_thin_arm64_macho_chained_rebase",
        "file_size": len(data),
        "cpu_type": CPU_TYPE_ARM64,
        "cpu_subtype": CPU_SUBTYPE_ARM64_ALL,
        "pointer_format": POINTER_FORMAT,
        "pointer_target_offset": POINTER_TARGET_OFFSET,
        "pointer_file_offset": SEGMENT_FILE_OFFSET + PAGE_START,
        "apple_sdk_used": False,
        "cases": {
            "valid": {
                "file": filename,
                "size_bytes": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        },
        "limitations": [
            "One __DATA segment, one page, and one 64-bit offset-format rebase pointer.",
            "No chained imports, external dependencies, symbols, or authenticated pointers.",
            "The binary is synthetic and does not contain an executable Xcode image.",
        ],
    }
    (output_dir / "fixture-manifest.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    print(json.dumps(write_fixtures(args.output_dir), indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
