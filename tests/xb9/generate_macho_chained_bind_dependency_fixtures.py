#!/usr/bin/env python3
"""Generate a chained-bind image and an explicitly supplied export provider."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path

MH_MAGIC_64 = 0xFEEDFACF
CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64_ALL = 0
CPU_TYPE_X86_64 = 0x01000007
CPU_SUBTYPE_X86_64_ALL = 3
MH_DYLIB = 6
LC_SEGMENT_64 = 0x19
LC_LOAD_DYLIB = 0xC
LC_ID_DYLIB = 0xD
LC_DYLD_EXPORTS_TRIE = 0x80000033
LC_DYLD_CHAINED_FIXUPS = 0x80000034
PAGE_SIZE = 0x1000
TEXT_FILE_SIZE = 0x1000
DATA_FILE_OFFSET = 0x1000
DATA_FILE_SIZE = 0x1000
CHAINED_FIXUPS_FILE_OFFSET = 0x2000
EXPORT_TRIE_FILE_OFFSET = 0x1000
IMAGE_BASE = 0x100000000
DATA_PAGE_START = 0x10
POINTER_FORMAT = 6  # DYLD_CHAINED_PTR_64_OFFSET
IMPORT_INSTALL_NAME = "@rpath/libExample.dylib"
DEPENDENCY_ID_NAME = "/Fixture/libExample.dylib"
FACADE_INSTALL_NAME = "@rpath/libFacade.dylib"
FACADE_ID_NAME = "/Fixture/libFacade.dylib"
PROVIDER_INSTALL_NAME = "@rpath/libProvider.dylib"
PROVIDER_ID_NAME = "/Fixture/libProvider.dylib"
EXPORTED_SYMBOL = b"_fixture_symbol"
PROVIDER_EXPORTED_SYMBOL = b"_provider_symbol"
EXPORT_ADDRESS = 0x200

HEADER = struct.Struct("<IiiIIIII")
SEGMENT = struct.Struct("<II16sQQQQIIII")
DYLIB_COMMAND = struct.Struct("<IIIIII")
LINKEDIT_COMMAND = struct.Struct("<IIII")


def _uleb(value: int) -> bytes:
    if value < 0:
        raise ValueError("ULEB128 cannot encode a negative value")
    encoded = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        encoded.append(byte | (0x80 if value else 0))
        if not value:
            return bytes(encoded)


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


def _dylib_command(command: int, install_name: str) -> bytes:
    encoded = install_name.encode("utf-8") + b"\0"
    command_size = (DYLIB_COMMAND.size + len(encoded) + 3) & ~3
    return (
        DYLIB_COMMAND.pack(command, command_size, DYLIB_COMMAND.size, 0, 0, 0)
        + encoded
        + bytes(command_size - DYLIB_COMMAND.size - len(encoded))
    )


def build_chained_bind_payload() -> bytes:
    """Build one import record and one DATA-segment page-start entry."""
    starts = (
        struct.pack("<III", 2, 0, 12)
        + struct.pack("<IHHQIH", 24, PAGE_SIZE, POINTER_FORMAT, DATA_FILE_OFFSET, 0, 1)
        + struct.pack("<H", DATA_PAGE_START)
    )
    imports_offset = 68
    symbols_offset = 72
    import_record = struct.pack("<I", 1)  # library ordinal 1, symbol-name offset 0
    symbols = EXPORTED_SYMBOL + b"\0"
    payload = (
        struct.pack(
            "<7I",
            0,              # fixups_version
            28,             # starts_offset
            imports_offset,
            symbols_offset,
            1,              # imports_count
            1,              # DYLD_CHAINED_IMPORT
            0,              # uncompressed symbol pool
        )
        + starts
        + b"\0" * (imports_offset - 28 - len(starts))
        + import_record
        + symbols
    )
    return payload


def build_main_fixture(*, install_name: str = IMPORT_INSTALL_NAME) -> bytes:
    """Build an ARM64 image with one chained bind to the supplied install name."""
    payload = build_chained_bind_payload()
    commands = (
        _segment_command(
            b"__TEXT", IMAGE_BASE, TEXT_FILE_SIZE,
            0, TEXT_FILE_SIZE, 5, 5,
        )
        + _segment_command(
            b"__DATA", IMAGE_BASE + DATA_FILE_OFFSET, DATA_FILE_SIZE,
            DATA_FILE_OFFSET, DATA_FILE_SIZE, 3, 3,
        )
        + _dylib_command(LC_LOAD_DYLIB, install_name)
        + LINKEDIT_COMMAND.pack(
            LC_DYLD_CHAINED_FIXUPS,
            LINKEDIT_COMMAND.size,
            CHAINED_FIXUPS_FILE_OFFSET,
            len(payload),
        )
    )
    header = HEADER.pack(
        MH_MAGIC_64,
        CPU_TYPE_ARM64,
        CPU_SUBTYPE_ARM64_ALL,
        MH_DYLIB,
        4,
        len(commands),
        0,
        0,
    )
    image = bytearray(CHAINED_FIXUPS_FILE_OFFSET + len(payload))
    image[:len(header + commands)] = header + commands
    struct.pack_into(
        "<Q",
        image,
        DATA_FILE_OFFSET + DATA_PAGE_START,
        1 << 63,  # bind, import table index zero, no addend, no next pointer
    )
    image[CHAINED_FIXUPS_FILE_OFFSET:] = payload
    return bytes(image)


def build_export_trie() -> bytes:
    """Build a single regular export terminal for EXPORTED_SYMBOL."""
    root_prefix = b"\0\x01" + EXPORTED_SYMBOL + b"\0"
    child_offset = len(root_prefix) + 1
    root = root_prefix + _uleb(child_offset)
    terminal = b"\0" + _uleb(EXPORT_ADDRESS)
    child = _uleb(len(terminal)) + terminal + b"\0"
    return root + child


def build_dependency_fixture(
    *,
    cpu_type: int = CPU_TYPE_ARM64,
    cpu_subtype: int = CPU_SUBTYPE_ARM64_ALL,
) -> bytes:
    """Build a parsed dylib containing one export and an install-name identity."""
    trie = build_export_trie()
    commands = (
        _segment_command(
            b"__TEXT", IMAGE_BASE + 0x100000, TEXT_FILE_SIZE,
            0, TEXT_FILE_SIZE, 5, 5,
        )
        + _dylib_command(LC_ID_DYLIB, DEPENDENCY_ID_NAME)
        + LINKEDIT_COMMAND.pack(
            LC_DYLD_EXPORTS_TRIE,
            LINKEDIT_COMMAND.size,
            EXPORT_TRIE_FILE_OFFSET,
            len(trie),
        )
    )
    header = HEADER.pack(
        MH_MAGIC_64,
        cpu_type,
        cpu_subtype,
        MH_DYLIB,
        3,
        len(commands),
        0,
        0,
    )
    image = bytearray(EXPORT_TRIE_FILE_OFFSET + len(trie))
    image[:len(header + commands)] = header + commands
    image[EXPORT_TRIE_FILE_OFFSET:] = trie
    return bytes(image)


def write_fixtures(output_dir: Path) -> dict:
    output_dir.mkdir(parents=True, exist_ok=True)
    cases = {
        "main": ("main-with-chained-bind.macho", build_main_fixture()),
        "dependency": ("libExample.dylib", build_dependency_fixture()),
        "wrong-architecture": (
            "libExample-x86_64.dylib",
            build_dependency_fixture(
                cpu_type=CPU_TYPE_X86_64,
                cpu_subtype=CPU_SUBTYPE_X86_64_ALL,
            ),
        ),
    }
    manifest = {
        "schema_version": 1,
        "fixture_kind": "synthetic_chained_bind_with_explicit_export_provider",
        "apple_sdk_used": False,
        "install_name": IMPORT_INSTALL_NAME,
        "symbol": EXPORTED_SYMBOL.decode("ascii"),
        "export_address_metadata": EXPORT_ADDRESS,
        "pointer_format": POINTER_FORMAT,
        "cases": {},
        "limitations": [
            "The main image has one chained bind pointer and one explicit dylib dependency.",
            "The dependency has one regular export and an LC_ID_DYLIB identity.",
            "The fixtures are synthetic and do not model a complete Apple runtime or Xcode binary.",
        ],
    }
    for case_name, (filename, data) in cases.items():
        (output_dir / filename).write_bytes(data)
        manifest["cases"][case_name] = {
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
    print(json.dumps(write_fixtures(args.output_dir), indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())


def build_reexport_export_trie(
    exported_symbol: bytes,
    imported_symbol: bytes,
    *,
    ordinal: int = 1,
) -> bytes:
    """Build one export-trie node that re-exports a renamed downstream symbol."""
    root_prefix = b"\0\x01" + exported_symbol + b"\0"
    child_offset = len(root_prefix) + 1
    root = root_prefix + _uleb(child_offset)
    terminal = b"\x08" + _uleb(ordinal) + imported_symbol + b"\0"
    child = _uleb(len(terminal)) + terminal + b"\0"
    return root + child


def build_reexport_facade_fixture() -> bytes:
    """Build a dylib that re-exports the root symbol from a second dependency."""
    trie = build_reexport_export_trie(EXPORTED_SYMBOL, PROVIDER_EXPORTED_SYMBOL)
    commands = (
        _segment_command(
            b"__TEXT", IMAGE_BASE + 0x200000, TEXT_FILE_SIZE,
            0, TEXT_FILE_SIZE, 5, 5,
        )
        + _dylib_command(LC_ID_DYLIB, FACADE_ID_NAME)
        + _dylib_command(LC_LOAD_DYLIB, PROVIDER_INSTALL_NAME)
        + LINKEDIT_COMMAND.pack(
            LC_DYLD_EXPORTS_TRIE,
            LINKEDIT_COMMAND.size,
            EXPORT_TRIE_FILE_OFFSET,
            len(trie),
        )
    )
    header = HEADER.pack(
        MH_MAGIC_64,
        CPU_TYPE_ARM64,
        CPU_SUBTYPE_ARM64_ALL,
        MH_DYLIB,
        4,
        len(commands),
        0,
        0,
    )
    image = bytearray(EXPORT_TRIE_FILE_OFFSET + len(trie))
    image[:len(header + commands)] = header + commands
    image[EXPORT_TRIE_FILE_OFFSET:] = trie
    return bytes(image)


def build_reexport_provider_fixture() -> bytes:
    """Build the terminal provider dylib with the renamed regular export."""
    trie = build_export_trie_for_symbol(PROVIDER_EXPORTED_SYMBOL, EXPORT_ADDRESS)
    commands = (
        _segment_command(
            b"__TEXT", IMAGE_BASE + 0x300000, TEXT_FILE_SIZE,
            0, TEXT_FILE_SIZE, 5, 5,
        )
        + _dylib_command(LC_ID_DYLIB, PROVIDER_ID_NAME)
        + LINKEDIT_COMMAND.pack(
            LC_DYLD_EXPORTS_TRIE,
            LINKEDIT_COMMAND.size,
            EXPORT_TRIE_FILE_OFFSET,
            len(trie),
        )
    )
    header = HEADER.pack(
        MH_MAGIC_64,
        CPU_TYPE_ARM64,
        CPU_SUBTYPE_ARM64_ALL,
        MH_DYLIB,
        3,
        len(commands),
        0,
        0,
    )
    image = bytearray(EXPORT_TRIE_FILE_OFFSET + len(trie))
    image[:len(header + commands)] = header + commands
    image[EXPORT_TRIE_FILE_OFFSET:] = trie
    return bytes(image)


def build_export_trie_for_symbol(symbol: bytes, address: int) -> bytes:
    """Build a single regular export using the standard trie node layout."""
    root_prefix = b"\0\x01" + symbol + b"\0"
    child_offset = len(root_prefix) + 1
    root = root_prefix + _uleb(child_offset)
    terminal = b"\0" + _uleb(address)
    child = _uleb(len(terminal)) + terminal + b"\0"
    return root + child
