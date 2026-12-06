#!/usr/bin/env python3
"""Generate a strict, no-import x86_64 Mach-O fixture for the Windows loader spike."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

MH_MAGIC_64 = 0xFEEDFACF
MH_EXECUTE = 2
CPU_TYPE_X86_64 = 0x01000007
CPU_SUBTYPE_X86_64_ALL = 3
CPU_TYPE_ARM64 = 0x0100000C
LC_SEGMENT_64 = 0x19
LC_MAIN = 0x80000028
VM_PROT_READ = 1
VM_PROT_WRITE = 2
VM_PROT_EXECUTE = 4

FILE_SIZE = 0x2000
ENTRY_OFFSET = 0x1000
VM_ADDRESS = 0x100000000
ENTRY_CODE = bytes.fromhex("B82A000000C3")

HEADER = struct.Struct("<IiiIIIII")
SEGMENT_COMMAND_64 = struct.Struct("<II16sQQQQiiII")
ENTRY_POINT_COMMAND = struct.Struct("<IIQQ")


def build_fixture(
    cpu_type: int = CPU_TYPE_X86_64,
    entry_offset: int = ENTRY_OFFSET,
) -> bytes:
    """Build one segment, one LC_MAIN, no imports, and one fixed x86_64 entry."""
    commands_size = SEGMENT_COMMAND_64.size + ENTRY_POINT_COMMAND.size
    header = HEADER.pack(
        MH_MAGIC_64,
        cpu_type,
        CPU_SUBTYPE_X86_64_ALL if cpu_type == CPU_TYPE_X86_64 else 0,
        MH_EXECUTE,
        2,
        commands_size,
        0,
        0,
    )
    segment = SEGMENT_COMMAND_64.pack(
        LC_SEGMENT_64,
        SEGMENT_COMMAND_64.size,
        b"__TEXT".ljust(16, b"\0"),
        VM_ADDRESS,
        FILE_SIZE,
        0,
        FILE_SIZE,
        VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE,
        VM_PROT_READ | VM_PROT_EXECUTE,
        0,
        0,
    )
    entry = ENTRY_POINT_COMMAND.pack(LC_MAIN, ENTRY_POINT_COMMAND.size, entry_offset, 0)

    image = bytearray(FILE_SIZE)
    commands = header + segment + entry
    image[: len(commands)] = commands
    image[ENTRY_OFFSET : ENTRY_OFFSET + len(ENTRY_CODE)] = ENTRY_CODE
    return bytes(image)


def write_fixtures(output_dir: Path) -> dict:
    output_dir.mkdir(parents=True, exist_ok=True)
    cases = {
        "valid": build_fixture(),
        "wrong-architecture": build_fixture(cpu_type=CPU_TYPE_ARM64),
        "entry-out-of-range": build_fixture(entry_offset=0x3000),
    }
    manifest = {
        "schema_version": 1,
        "fixture_kind": "synthetic_macho_no_imports",
        "file_size": FILE_SIZE,
        "entry_offset": ENTRY_OFFSET,
        "entry_machine_code_hex": ENTRY_CODE.hex(),
        "apple_sdk_used": False,
        "cases": {},
        "limitations": [
            "The executable contains one __TEXT segment and one LC_MAIN command only.",
            "It has no imports, dylibs, relocations, Objective-C metadata, or Apple frameworks.",
            "The entry consists only of mov eax, 42; ret and does not exercise general Darwin ABI behavior.",
        ],
    }
    for name, data in cases.items():
        filename = f"{name}.macho"
        (output_dir / filename).write_bytes(data)
        manifest["cases"][name] = {
            "file": filename,
            "size_bytes": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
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
    manifest = write_fixtures(args.output_dir)
    print(json.dumps(manifest, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
