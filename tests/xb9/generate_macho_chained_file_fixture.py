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
TEXT_FILE_SIZE = 0x100
DATA_FILE_OFFSET = 0x100
DATA_FILE_SIZE = PAGE_SIZE
TEXT_VM_ADDRESS = 0x100000000
DATA_VM_ADDRESS = TEXT_VM_ADDRESS + TEXT_FILE_SIZE
DATA_SEGMENT_INDEX = 1
PAGE_START = 0x10
CHAINED_FIXUPS_FILE_OFFSET = DATA_FILE_OFFSET + DATA_FILE_SIZE
POINTER_FORMAT = 6  # DYLD_CHAINED_PTR_64_OFFSET
POINTER_TARGET_OFFSET = 0x123

HEADER = struct.Struct("<IiiIIIII")
SEGMENT = struct.Struct("<II16sQQQQIIII")
FIXUPS_COMMAND = struct.Struct("<IIII")


def build_payload() -> bytes:
    """Build a v0 starts table with one chained page in segment index one."""
    payload = bytearray(struct.pack(
        "<7I",
        0,   # fixups_version
        28,  # starts_offset
        64,  # imports_offset (empty import table)
        64,  # symbols_offset (empty symbol pool)
        0,   # imports_count
        1,   # DYLD_CHAINED_IMPORT
        0,   # uncompressed symbol pool
    ))
    payload += struct.pack("<III", 2, 0, 12)  # two segments; segment 1 starts at +12
    payload += struct.pack(
        "<IHHQIH",
        24, PAGE_SIZE, POINTER_FORMAT, TEXT_FILE_SIZE, 0, 1,
    )
    payload += struct.pack("<H", PAGE_START)
    payload += b"\0"  # keep the empty symbols-pool offset inside the payload
    return bytes(payload)


def _segment_command(
    name: bytes,
    vm_address: int,
    vm_size: int,
    file_offset: int,
    file_size: int,
    max_protection: int,
    initial_protection: int,
) -> bytes:
    return SEGMENT.pack(
        LC_SEGMENT_64,
        SEGMENT.size,
        name.ljust(16, b"\0"),
        vm_address,
        vm_size,
        file_offset,
        file_size,
        max_protection,
        initial_protection,
        0,
        0,
    )


def build_fixture(*, include_chained_fixups: bool = True) -> bytes:
    """Create a thin ARM64 Mach-O file with __TEXT and __DATA segments."""
    payload = build_payload()
    commands = (
        _segment_command(
            b"__TEXT", TEXT_VM_ADDRESS, TEXT_FILE_SIZE,
            0, TEXT_FILE_SIZE, 5, 5,
        )
        + _segment_command(
            b"__DATA", DATA_VM_ADDRESS, DATA_FILE_SIZE,
            DATA_FILE_OFFSET, DATA_FILE_SIZE, 3, 3,
        )
    )
    command_count = 2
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
    struct.pack_into(
        "<Q", image, DATA_FILE_OFFSET + PAGE_START, POINTER_TARGET_OFFSET
    )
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
        "pointer_file_offset": DATA_FILE_OFFSET + PAGE_START,
        "data_segment_index": DATA_SEGMENT_INDEX,
        "apple_sdk_used": False,
        "cases": {
            "valid": {
                "file": filename,
                "size_bytes": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        },
        "limitations": [
            "Two segments (__TEXT and __DATA), one page, and one offset-format rebase pointer.",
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
