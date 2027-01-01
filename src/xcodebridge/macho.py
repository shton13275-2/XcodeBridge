"""Read-only Mach-O metadata parser.

This module never executes or maps code from the input file.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any


class MachOParseError(ValueError):
    """Raised when a Mach-O file is malformed or unsupported."""


THIN_MAGICS = {
    b"\xce\xfa\xed\xfe": ("<", False),
    b"\xfe\xed\xfa\xce": (">", False),
    b"\xcf\xfa\xed\xfe": ("<", True),
    b"\xfe\xed\xfa\xcf": (">", True),
}
FAT_MAGICS = {
    b"\xca\xfe\xba\xbe": (">", False),
    b"\xbe\xba\xfe\xca": ("<", False),
    b"\xca\xfe\xba\xbf": (">", True),
    b"\xbf\xba\xfe\xca": ("<", True),
}

FILE_TYPES = {
    1: "MH_OBJECT",
    2: "MH_EXECUTE",
    3: "MH_FVMLIB",
    4: "MH_CORE",
    5: "MH_PRELOAD",
    6: "MH_DYLIB",
    7: "MH_DYLINKER",
    8: "MH_BUNDLE",
    9: "MH_DYLIB_STUB",
    10: "MH_DSYM",
    11: "MH_KEXT_BUNDLE",
}

COMMAND_NAMES = {
    0x1: "LC_SEGMENT",
    0x2: "LC_SYMTAB",
    0x5: "LC_UNIXTHREAD",
    0xB: "LC_DYSYMTAB",
    0xC: "LC_LOAD_DYLIB",
    0xD: "LC_ID_DYLIB",
    0xE: "LC_LOAD_DYLINKER",
    0x18: "LC_LOAD_WEAK_DYLIB",
    0x1B: "LC_UUID",
    0x1D: "LC_CODE_SIGNATURE",
    0x1F: "LC_REEXPORT_DYLIB",
    0x20: "LC_LAZY_LOAD_DYLIB",
    0x23: "LC_LOAD_UPWARD_DYLIB",
    0x24: "LC_VERSION_MIN_MACOSX",
    0x25: "LC_VERSION_MIN_IPHONEOS",
    0x22: "LC_DYLD_INFO",
    0x80000022: "LC_DYLD_INFO_ONLY",
    0x26: "LC_FUNCTION_STARTS",
    0x28: "LC_MAIN",
    0x2C: "LC_VERSION_MIN_TVOS",
    0x2F: "LC_VERSION_MIN_WATCHOS",
    0x32: "LC_BUILD_VERSION",
    0x80000033: "LC_DYLD_EXPORTS_TRIE",
    0x80000034: "LC_DYLD_CHAINED_FIXUPS",
    0x8000001C: "LC_RPATH",
    0x19: "LC_SEGMENT_64",
}

DYLIB_COMMANDS = {0xC, 0xD, 0x18, 0x1F, 0x20, 0x23}


@dataclass
class Section:
    name: str
    segment_name: str
    address: int
    size: int
    file_offset: int
    alignment: int
    flags: int
    relocation_offset: int = 0
    relocation_count: int = 0


@dataclass
class Segment:
    name: str
    vm_address: int
    vm_size: int
    file_offset: int
    file_size: int
    max_protection: int
    initial_protection: int
    section_count: int
    sections: list[Section] = field(default_factory=list)


@dataclass
class Symbol:
    name: str
    symbol_type: int
    section_index: int
    description: int
    value: int


@dataclass
class LoadCommand:
    command: int
    name: str
    size: int
    details: dict[str, Any] = field(default_factory=dict)


def dependency_architectures_match(
    left: tuple[int, int, str], right: tuple[int, int, str],
) -> bool:
    """Compare (CPU, raw subtype, image kind) for an import or dependency."""
    if left[:2] == right[:2]:
        return True
    # ld64.lld adds CPU_SUBTYPE_LIB64 to dynamic macOS x86_64 executables
    # only. Keep the raw signed subtype for parsing and FAT consistency.
    x86_64 = 0x01000007
    if left[0] != x86_64 or right[0] != x86_64:
        return False
    return {(kind, subtype & 0xffffffff) for _, subtype, kind in (left, right)} == {
        ("MH_EXECUTE", 0x80000003), ("MH_DYLIB", 3),
    }


@dataclass
class ThinImage:
    format: str
    endian: str
    cpu_type: int
    cpu_subtype: int
    file_type: int
    file_type_name: str
    command_count: int
    command_bytes: int
    flags: int
    reserved: int | None
    commands: list[LoadCommand]
    segments: list[Segment]
    symbols: list[Symbol]
    dylibs: list[str]
    rpaths: list[str]
    build_version: dict[str, int] | None

    def matches_dependency_architecture(self, other: ThinImage) -> bool:
        return dependency_architectures_match(
            (self.cpu_type, self.cpu_subtype, self.file_type_name),
            (other.cpu_type, other.cpu_subtype, other.file_type_name),
        )


@dataclass
class FatSlice:
    cpu_type: int
    cpu_subtype: int
    offset: int
    size: int
    align: int
    image: ThinImage


@dataclass
class MachOFile:
    format: str
    slices: list[FatSlice]


def _need(data: bytes, offset: int, size: int, label: str) -> None:
    if offset < 0 or size < 0 or offset > len(data) or size > len(data) - offset:
        raise MachOParseError(f"{label} is outside the available file data")


def _need_in_segment(
    data: bytes, offset: int, size: int, segment_offset: int, segment_size: int, label: str
) -> None:
    segment_end = segment_offset + segment_size
    if offset < segment_offset or offset > segment_end or size > segment_end - offset:
        raise MachOParseError(f"{label} is outside its containing segment")
    _need(data, offset, size, label)


def _validate_section_layout(
    address: int, size: int, alignment: int, segment_address: int, segment_size: int, label: str
) -> None:
    if alignment > 31:
        raise MachOParseError(f"{label} has an invalid alignment exponent")
    segment_end = segment_address + segment_size
    if address < segment_address or address > segment_end or size > segment_end - address:
        raise MachOParseError(f"{label} is outside its containing virtual-memory segment")


def _cstring(data: bytes, offset: int, limit: int, label: str) -> str:
    if offset < 0 or offset >= limit or limit > len(data):
        raise MachOParseError(f"invalid {label} string offset")
    end = data.find(b"\0", offset, limit)
    if end < 0:
        raise MachOParseError(f"unterminated {label} string")
    return data[offset:end].decode("utf-8", errors="replace")


def _read_uleb(data: bytes, cursor: int, label: str) -> tuple[int, int]:
    value = 0
    shift = 0
    for _ in range(10):
        if cursor >= len(data):
            raise MachOParseError(f"truncated {label} ULEB128")
        byte = data[cursor]
        cursor += 1
        payload = byte & 0x7F
        if shift == 63 and payload > 1:
            raise MachOParseError(f"overflowing {label} ULEB128")
        value |= payload << shift
        if byte & 0x80 == 0:
            return value, cursor
        shift += 7
    raise MachOParseError(f"overlong {label} ULEB128")


def _read_sleb(data: bytes, cursor: int, label: str) -> tuple[int, int]:
    value = 0
    shift = 0
    byte = 0
    for _ in range(10):
        if cursor >= len(data):
            raise MachOParseError(f"truncated {label} SLEB128")
        byte = data[cursor]
        cursor += 1
        value |= (byte & 0x7F) << shift
        shift += 7
        if byte & 0x80 == 0:
            if shift < 64 and byte & 0x40:
                value |= -(1 << shift)
            if value < -(1 << 63) or value > (1 << 63) - 1:
                raise MachOParseError(f"overflowing {label} SLEB128")
            return value, cursor
    raise MachOParseError(f"overlong {label} SLEB128")


def _read_stream_string(data: bytes, cursor: int, label: str) -> tuple[str, int]:
    end = data.find(b"\0", cursor)
    if end < 0:
        raise MachOParseError(f"unterminated {label} symbol string")
    return data[cursor:end].decode("utf-8", errors="replace"), end + 1


def _decode_dyld_stream(data: bytes, stream_name: str) -> list[dict[str, Any]]:
    """Decode dyld opcode syntax into metadata; never applies fixups."""
    if stream_name == "rebase":
        names = {
            0x00: "DONE", 0x10: "SET_TYPE_IMM",
            0x20: "SET_SEGMENT_AND_OFFSET_ULEB", 0x30: "ADD_ADDR_ULEB",
            0x40: "ADD_ADDR_IMM_SCALED", 0x50: "DO_REBASE_IMM_TIMES",
            0x60: "DO_REBASE_ULEB_TIMES", 0x70: "DO_REBASE_ADD_ADDR_ULEB",
            0x80: "DO_REBASE_ULEB_TIMES_SKIPPING_ULEB",
        }
    elif stream_name in {"bind", "weak_bind", "lazy_bind"}:
        names = {
            0x00: "DONE", 0x10: "SET_DYLIB_ORDINAL_IMM",
            0x20: "SET_DYLIB_ORDINAL_ULEB", 0x30: "SET_DYLIB_SPECIAL_IMM",
            0x40: "SET_SYMBOL_TRAILING_FLAGS_IMM", 0x50: "SET_TYPE_IMM",
            0x60: "SET_ADDEND_SLEB", 0x70: "SET_SEGMENT_AND_OFFSET_ULEB",
            0x80: "ADD_ADDR_ULEB", 0x90: "DO_BIND",
            0xA0: "DO_BIND_ADD_ADDR_ULEB", 0xB0: "DO_BIND_ADD_ADDR_IMM_SCALED",
            0xC0: "DO_BIND_ULEB_TIMES_SKIPPING_ULEB",
        }
    else:
        return []

    operations: list[dict[str, Any]] = []
    cursor = 0
    while cursor < len(data):
        byte = data[cursor]
        cursor += 1
        opcode, immediate = byte & 0xF0, byte & 0x0F
        if opcode not in names:
            raise MachOParseError(f"unsupported {stream_name} opcode 0x{byte:02x}")
        item: dict[str, Any] = {"opcode": names[opcode], "immediate": immediate}
        if opcode in {0x20, 0x30, 0x60, 0x70, 0x80} and stream_name == "rebase":
            if opcode in {0x20, 0x30, 0x60, 0x70, 0x80}:
                value, cursor = _read_uleb(data, cursor, stream_name)
                item["value"] = value
            if opcode == 0x80:
                skip, cursor = _read_uleb(data, cursor, stream_name)
                item["skip"] = skip
        elif stream_name != "rebase":
            if opcode in {0x20, 0x80, 0xA0}:
                value, cursor = _read_uleb(data, cursor, stream_name)
                item["value"] = value
            elif opcode == 0x30:
                item["special_ordinal"] = immediate - 16 if immediate >= 8 else immediate
            elif opcode == 0x40:
                item["symbol"], cursor = _read_stream_string(data, cursor, stream_name)
            elif opcode == 0x60:
                item["addend"], cursor = _read_sleb(data, cursor, stream_name)
            elif opcode == 0x70:
                offset, cursor = _read_uleb(data, cursor, stream_name)
                item["segment_index"] = immediate
                item["offset"] = offset
            elif opcode == 0xC0:
                count, cursor = _read_uleb(data, cursor, stream_name)
                skip, cursor = _read_uleb(data, cursor, stream_name)
                item["count"] = count
                item["skip"] = skip
        if opcode == 0x00:
            if stream_name != "lazy_bind":
                operations.append(item)
                break
            operations.append(item)
            continue
        operations.append(item)
    return operations



def _decode_chained_ptr_64(raw: int, pointer_format: int) -> dict[str, Any]:
    """Decode one 64-bit chained-pointer word; never follows its next field."""
    if isinstance(raw, bool) or not isinstance(raw, int) or raw < 0 or raw > 0xFFFFFFFFFFFFFFFF:
        raise MachOParseError("chained pointer word is outside the unsigned 64-bit range")
    if pointer_format not in {2, 6}:
        raise MachOParseError(f"unsupported 64-bit chained pointer format ({pointer_format})")

    next_value = (raw >> 51) & 0xFFF
    if raw >> 63:
        reserved = (raw >> 32) & 0x7FFFF
        return {
            "pointer_format": pointer_format, "kind": "bind",
            "ordinal": raw & 0xFFFFFF, "addend": (raw >> 24) & 0xFF,
            "reserved": reserved, "reserved_is_zero": reserved == 0,
            "next": next_value,
        }

    reserved = (raw >> 44) & 0x7F
    return {
        "pointer_format": pointer_format, "kind": "rebase",
        "target": raw & 0xFFFFFFFFF,
        "target_kind": "vm_address" if pointer_format == 2 else "vm_offset",
        "high8": (raw >> 36) & 0xFF,
        "reserved": reserved, "reserved_is_zero": reserved == 0,
        "next": next_value,
    }


def _decode_chained_ptr_arm64e(raw: int, pointer_format: int) -> dict[str, Any]:
    """Decode ARM64E pointer metadata without authenticating or applying it."""
    if isinstance(raw, bool) or not isinstance(raw, int) or raw < 0 or raw > 0xFFFFFFFFFFFFFFFF:
        raise MachOParseError("ARM64E chained pointer word is outside the unsigned 64-bit range")
    if pointer_format not in {1, 9, 12}:
        raise MachOParseError(f"unsupported ARM64E chained pointer format ({pointer_format})")

    is_bind = bool((raw >> 62) & 1)
    is_authenticated = bool((raw >> 63) & 1)
    next_value = (raw >> 51) & 0x7FF
    if is_authenticated:
        diversity = (raw >> 32) & 0xFFFF
        address_diversity = bool((raw >> 48) & 1)
        key = (raw >> 49) & 0x3
        common = {
            "pointer_format": pointer_format, "authenticated": True,
            "diversity": diversity, "address_diversity": address_diversity,
            "key": key, "next": next_value,
        }
        if is_bind:
            ordinal_bits = 24 if pointer_format == 12 else 16
            zero_bits = 8 if pointer_format == 12 else 16
            zero = (raw >> ordinal_bits) & ((1 << zero_bits) - 1)
            return {
                **common, "kind": "bind", "ordinal": raw & ((1 << ordinal_bits) - 1),
                "zero": zero, "zero_is_zero": zero == 0,
            }
        return {
            **common, "kind": "rebase",
            "target": raw & 0xFFFFFFFF, "target_kind": "runtime_offset",
        }

    if is_bind:
        ordinal_bits = 24 if pointer_format == 12 else 16
        zero_bits = 8 if pointer_format == 12 else 16
        zero = (raw >> ordinal_bits) & ((1 << zero_bits) - 1)
        addend_bits = (raw >> 32) & 0x7FFFF
        addend = addend_bits - (1 << 19) if addend_bits & (1 << 18) else addend_bits
        return {
            "pointer_format": pointer_format, "kind": "bind",
            "authenticated": False, "ordinal": raw & ((1 << ordinal_bits) - 1),
            "zero": zero, "zero_is_zero": zero == 0,
            "addend": addend, "next": next_value,
        }

    return {
        "pointer_format": pointer_format, "kind": "rebase",
        "authenticated": False,
        "target": raw & ((1 << 43) - 1),
        "target_kind": "vm_address" if pointer_format == 1 else "vm_offset",
        "high8": (raw >> 43) & 0xFF, "next": next_value,
    }


def _decode_chained_ptr_arm64e_shared_cache(raw: int) -> dict[str, Any]:
    """Decode an ARM64E shared-cache rebase word without applying authentication."""
    if isinstance(raw, bool) or not isinstance(raw, int) or raw < 0 or raw > 0xFFFFFFFFFFFFFFFF:
        raise MachOParseError("shared-cache chained pointer word is outside the unsigned 64-bit range")

    is_authenticated = bool(raw >> 63)
    next_value = (raw >> 52) & 0x7FF
    runtime_offset = raw & ((1 << 34) - 1)
    if is_authenticated:
        return {
            "pointer_format": 13, "kind": "rebase", "authenticated": True,
            "target": runtime_offset, "target_kind": "shared_cache_offset",
            "diversity": (raw >> 34) & 0xFFFF,
            "address_diversity": bool((raw >> 50) & 1),
            "key_is_data": bool((raw >> 51) & 1),
            "next": next_value,
        }

    unused = (raw >> 42) & 0x3FF
    return {
        "pointer_format": 13, "kind": "rebase", "authenticated": False,
        "target": runtime_offset, "target_kind": "shared_cache_offset",
        "high8": (raw >> 34) & 0xFF,
        "unused": unused, "unused_is_zero": unused == 0,
        "next": next_value,
    }
def _read_chained_ptr_64_page_starts(
    data: bytes, file_segments: list[Segment], starts_info: dict[str, Any], endian: str,
) -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    """Read each 64-bit chain start and follow only bounded next links."""
    pointer_format = starts_info["pointer_format"]
    if pointer_format not in {1, 2, 6, 9, 12, 13}:
        return [], []
    if not any(starts_info["page_start_chains"]):
        return [], []
    segment_index = starts_info["segment_index"]
    if segment_index >= len(file_segments):
        raise MachOParseError(
            f"chained-fixups segment index {segment_index} has no matching Mach-O segment"
        )
    segment = file_segments[segment_index]
    page_size = starts_info["page_size"]
    if page_size not in {0x1000, 0x4000}:
        raise MachOParseError("chained-fixups page size must be 0x1000 or 0x4000")
    next_stride = 8 if pointer_format in {1, 9, 12, 13} else 4

    first_words: list[dict[str, Any]] = []
    decoded_chains: list[dict[str, Any]] = []
    for page_index, page_starts in enumerate(starts_info["page_start_chains"]):
        page_base = page_index * page_size
        for start_offset in page_starts:
            current_offset = start_offset
            chain_words: list[dict[str, Any]] = []
            for _ in range(page_size // next_stride):
                if current_offset < 0 or current_offset + 8 > page_size:
                    raise MachOParseError(
                        f"chained-fixups page {page_index} chain link does not fit an 8-byte pointer in its page"
                    )
                if page_base > segment.file_size or current_offset > segment.file_size - page_base:
                    raise MachOParseError(
                        f"chained-fixups page {page_index} chain link is outside its segment file data"
                    )
                relative_offset = page_base + current_offset
                if 8 > segment.file_size - relative_offset:
                    raise MachOParseError(
                        f"chained-fixups page {page_index} chain word exceeds its segment file data"
                    )
                file_offset = segment.file_offset + relative_offset
                _need_in_segment(
                    data, file_offset, 8, segment.file_offset, segment.file_size,
                    f"chained-fixups segment {segment_index} page {page_index} pointer word",
                )
                raw_word = struct.unpack_from(endian + "Q", data, file_offset)[0]
                if pointer_format == 13:
                    decoded = _decode_chained_ptr_arm64e_shared_cache(raw_word)
                elif pointer_format in {1, 9, 12}:
                    decoded = _decode_chained_ptr_arm64e(raw_word, pointer_format)
                else:
                    decoded = _decode_chained_ptr_64(raw_word, pointer_format)
                word = {
                    "page_index": page_index,
                    "page_offset": current_offset,
                    "file_offset": file_offset,
                    "raw_word": raw_word,
                    "decoded": decoded,
                }
                if not chain_words:
                    first_words.append(word)
                chain_words.append(word)
                next_count = decoded["next"]
                if next_count == 0:
                    break
                current_offset += next_count * next_stride
            else:
                raise MachOParseError(
                    f"chained-fixups page {page_index} chain exceeds the page traversal limit"
                )
            decoded_chains.append({
                "page_index": page_index,
                "start_offset": start_offset,
                "next_stride_bytes": next_stride,
                "words": chain_words,
            })
    return first_words, decoded_chains

def _decode_page_start_chains(
    page_starts: list[int], overflow_starts: list[int],
) -> list[list[int]]:
    """Decode MULTI page-start references without reading or following pointers."""
    all_starts = page_starts + overflow_starts
    decoded: list[list[int]] = []
    for page_index, value in enumerate(page_starts):
        if value == 0xFFFF:  # DYLD_CHAINED_PTR_START_NONE
            decoded.append([])
            continue
        if value & 0x8000:  # DYLD_CHAINED_PTR_START_MULTI
            overflow_index = value & 0x7FFF
            if overflow_index < len(page_starts) or overflow_index >= len(all_starts):
                raise MachOParseError(
                    f"chained-fixups page {page_index} has an invalid MULTI overflow index"
                )
            starts: list[int] = []
            cursor = overflow_index
            while cursor < len(all_starts):
                entry = all_starts[cursor]
                starts.append(entry & 0x7FFF)  # DYLD_CHAINED_PTR_START_LAST
                cursor += 1
                if entry & 0x8000:
                    break
            else:
                raise MachOParseError(
                    f"chained-fixups page {page_index} MULTI starts lack a LAST marker"
                )
            if not (all_starts[cursor - 1] & 0x8000):
                raise MachOParseError(
                    f"chained-fixups page {page_index} MULTI starts lack a LAST marker"
                )
            decoded.append(starts)
            continue
        decoded.append([value])
    return decoded

def _parse_chained_starts(payload: bytes, starts_offset: int, endian: str) -> list[dict[str, Any]]:
    """Inventory starts-in-image/segment tables without following pointer chains."""
    _need(payload, starts_offset, 4, "chained-fixups starts-in-image segment count")
    segment_count = struct.unpack_from(endian + "I", payload, starts_offset)[0]
    offsets_size = segment_count * 4
    if offsets_size > len(payload) - starts_offset - 4:
        raise MachOParseError("chained-fixups starts-in-image offsets exceed payload")
    starts_header_size = 4 + offsets_size
    segments: list[dict[str, Any]] = []
    known_formats = {
        1: "DYLD_CHAINED_PTR_ARM64E", 2: "DYLD_CHAINED_PTR_64",
        3: "DYLD_CHAINED_PTR_32", 4: "DYLD_CHAINED_PTR_32_CACHE",
        5: "DYLD_CHAINED_PTR_32_FIRMWARE", 6: "DYLD_CHAINED_PTR_64_OFFSET",
        7: "DYLD_CHAINED_PTR_ARM64E_KERNEL", 8: "DYLD_CHAINED_PTR_64_KERNEL_CACHE",
        9: "DYLD_CHAINED_PTR_ARM64E_USERLAND", 10: "DYLD_CHAINED_PTR_ARM64E_FIRMWARE",
        11: "DYLD_CHAINED_PTR_X86_64_KERNEL_CACHE", 12: "DYLD_CHAINED_PTR_ARM64E_USERLAND24",
        13: "DYLD_CHAINED_PTR_ARM64E_SHARED_CACHE", 14: "DYLD_CHAINED_PTR_ARM64E_SEGMENTED",
    }
    for index in range(segment_count):
        relative = struct.unpack_from(endian + "I", payload, starts_offset + 4 + index * 4)[0]
        if relative == 0:
            segments.append({"segment_index": index, "present": False})
            continue
        if relative < starts_header_size or relative > len(payload) - starts_offset:
            raise MachOParseError("chained-fixups segment-start offset is outside starts table")
        segment_pos = starts_offset + relative
        _need(payload, segment_pos, 22, f"chained-fixups segment {index} starts header")
        size, page_size, pointer_format, segment_offset, max_valid_pointer, page_count = struct.unpack_from(
            endian + "IHHQIH", payload, segment_pos
        )
        if size < 22:
            raise MachOParseError(f"chained-fixups segment {index} starts size is too small")
        if size > len(payload) - segment_pos:
            raise MachOParseError(f"chained-fixups segment {index} starts size exceeds payload")
        if (size - 22) % 2:
            raise MachOParseError(f"chained-fixups segment {index} starts structure has a partial page-start entry")
        page_bytes = page_count * 2
        if page_bytes > size - 22:
            raise MachOParseError(f"chained-fixups segment {index} page-start array exceeds structure")
        page_starts = list(struct.unpack_from(endian + f"{page_count}H", payload, segment_pos + 22)) if page_count else []
        overflow_count = (size - 22 - page_bytes) // 2
        overflow_pos = segment_pos + 22 + page_bytes
        overflow_starts = list(struct.unpack_from(endian + f"{overflow_count}H", payload, overflow_pos)) if overflow_count else []
        page_start_chains = _decode_page_start_chains(page_starts, overflow_starts)
        segments.append({
            "segment_index": index, "present": True, "size": size,
            "page_size": page_size, "pointer_format": pointer_format,
            "pointer_format_name": known_formats.get(pointer_format),
            "pointer_format_supported": pointer_format in known_formats,
            "segment_offset": segment_offset, "max_valid_pointer": max_valid_pointer,
            "page_count": page_count, "page_starts": page_starts,
            "page_start_overflow": overflow_starts,
            "page_start_chains": page_start_chains,
        })
    return segments


def _parse_chained_imports(
    payload: bytes, imports_offset: int, symbols_offset: int,
    imports_count: int, imports_format: int, symbols_format: int, endian: str,
) -> dict[str, Any]:
    """Decode chained import records and bounded uncompressed symbol names only."""
    entry_sizes = {1: 4, 2: 8, 3: 16}
    if imports_format not in entry_sizes:
        raise MachOParseError(f"unsupported chained-fixups imports format ({imports_format})")
    entry_size = entry_sizes[imports_format]
    table_size = imports_count * entry_size
    if table_size > len(payload) - imports_offset:
        raise MachOParseError("chained-fixups imports table exceeds its payload")
    imports_end = imports_offset + table_size
    if imports_end > symbols_offset:
        raise MachOParseError("chained-fixups imports table overlaps the symbols pool")

    symbols_supported = symbols_format == 0
    records: list[dict[str, Any]] = []
    for index in range(imports_count):
        entry_offset = imports_offset + index * entry_size
        if imports_format in {1, 2}:
            raw = struct.unpack_from(endian + "I", payload, entry_offset)[0]
            ordinal = raw & 0xFF
            if ordinal & 0x80:
                ordinal -= 0x100
            weak_import = bool((raw >> 8) & 1)
            name_offset = raw >> 9
            addend = struct.unpack_from(endian + "i", payload, entry_offset + 4)[0] if imports_format == 2 else 0
            reserved = 0
        else:
            raw = struct.unpack_from(endian + "Q", payload, entry_offset)[0]
            ordinal = raw & 0xFFFF
            if ordinal & 0x8000:
                ordinal -= 0x10000
            weak_import = bool((raw >> 16) & 1)
            reserved = (raw >> 17) & 0x7FFF
            name_offset = (raw >> 32) & 0xFFFFFFFF
            addend = struct.unpack_from(endian + "q", payload, entry_offset + 8)[0]

        symbol_name = None
        if symbols_supported:
            if name_offset >= len(payload) - symbols_offset:
                raise MachOParseError(f"chained import {index} has a symbol-name offset outside the symbols pool")
            symbol_name = _cstring(payload, symbols_offset + name_offset, len(payload), f"chained import {index} symbol")
        records.append({
            "index": index, "library_ordinal": ordinal, "weak_import": weak_import,
            "name_offset": name_offset, "symbol_name": symbol_name,
            "addend": addend, "reserved": reserved,
        })
    return {
        "entry_size": entry_size, "imports_end": imports_end,
        "symbols_format": symbols_format, "symbols_supported": symbols_supported,
        "imports": records,
    }


def _parse_export_trie(data: bytes, *, max_nodes: int = 100_000) -> list[dict[str, Any]]:
    """Decode a bounded dyld export trie into symbol metadata; never resolves or loads symbols."""
    if not isinstance(data, bytes):
        raise TypeError("export trie data must be bytes")
    if isinstance(max_nodes, bool) or not isinstance(max_nodes, int) or max_nodes < 1:
        raise ValueError("max_nodes must be a positive integer")
    if not data:
        return []

    known_flags = 0x03 | 0x04 | 0x08 | 0x10 | 0x20
    kind_names = {0: "regular", 1: "thread_local", 2: "absolute"}
    exports: list[dict[str, Any]] = []
    active_offsets: set[int] = set()
    node_visits = 0

    def visit(node_offset: int, prefix: str, depth: int) -> None:
        nonlocal node_visits
        if depth > 512:
            raise MachOParseError("export trie exceeds the maximum traversal depth")
        if node_offset < 0 or node_offset >= len(data):
            raise MachOParseError("export trie child node offset is outside the trie")
        if node_offset in active_offsets:
            raise MachOParseError("export trie contains a child cycle")
        node_visits += 1
        if node_visits > max_nodes:
            raise MachOParseError("export trie exceeds the configured node limit")

        active_offsets.add(node_offset)
        try:
            terminal_size, cursor = _read_uleb(data, node_offset, "export trie terminal size")
            terminal_end = cursor + terminal_size
            if terminal_end < cursor or terminal_end > len(data):
                raise MachOParseError("export trie terminal payload exceeds the trie")
            if terminal_size:
                terminal = data[cursor:terminal_end]
                flags, terminal_cursor = _read_uleb(terminal, 0, "export trie flags")
                kind = flags & 0x03
                if kind not in kind_names:
                    raise MachOParseError("export trie symbol has an invalid kind")
                is_reexport = bool(flags & 0x08)
                has_stub_resolver = bool(flags & 0x10)
                if is_reexport and has_stub_resolver:
                    raise MachOParseError("export trie symbol cannot be both re-exported and stub-resolved")
                record: dict[str, Any] = {
                    "name": prefix, "node_offset": node_offset, "flags": flags,
                    "kind": kind_names[kind],
                    "weak_definition": bool(flags & 0x04),
                    "reexport": is_reexport,
                    "stub_and_resolver": has_stub_resolver,
                    "static_resolver": bool(flags & 0x20),
                    "unknown_flags": flags & ~known_flags,
                }
                if is_reexport:
                    ordinal, terminal_cursor = _read_uleb(terminal, terminal_cursor, "export trie re-export ordinal")
                    import_name, terminal_cursor = _read_stream_string(terminal, terminal_cursor, "export trie re-export")
                    record.update(ordinal=ordinal, import_name=import_name)
                elif has_stub_resolver:
                    stub_address, terminal_cursor = _read_uleb(terminal, terminal_cursor, "export trie stub address")
                    resolver_address, terminal_cursor = _read_uleb(terminal, terminal_cursor, "export trie resolver address")
                    record.update(address=stub_address, stub_address=stub_address, resolver_address=resolver_address)
                else:
                    address, terminal_cursor = _read_uleb(terminal, terminal_cursor, "export trie address")
                    record["address"] = address
                if terminal_cursor != len(terminal):
                    raise MachOParseError("export trie terminal payload has trailing or unconsumed bytes")
                exports.append(record)

            cursor = terminal_end
            if cursor >= len(data):
                raise MachOParseError("export trie node is missing its child count")
            child_count = data[cursor]
            cursor += 1
            children: list[tuple[str, int]] = []
            for _ in range(child_count):
                edge_end = data.find(b"\0", cursor)
                if edge_end < 0:
                    raise MachOParseError("export trie child edge is not NUL-terminated")
                edge_bytes = data[cursor:edge_end]
                if not edge_bytes:
                    raise MachOParseError("export trie contains an empty child edge")
                try:
                    edge = edge_bytes.decode("utf-8")
                except UnicodeDecodeError as exc:
                    raise MachOParseError("export trie child edge is not valid UTF-8") from exc
                child_offset, cursor = _read_uleb(data, edge_end + 1, "export trie child offset")
                if child_offset >= len(data):
                    raise MachOParseError("export trie child node offset is outside the trie")
                children.append((edge, child_offset))

            for edge, child_offset in children:
                visit(child_offset, prefix + edge, depth + 1)
        finally:
            active_offsets.remove(node_offset)

    visit(0, "", 0)
    return exports


def _build_chained_import_binding_hints(
    imports: list[dict[str, Any]], dylibs: list[str],
    exports_by_name: dict[str, dict[str, Any]],
) -> list[dict[str, Any]]:
    """Annotate chained imports with static lookup scope hints; never resolves external symbols."""
    special_ordinals = {
        -1: "main_executable",
        -2: "flat_lookup",
        -3: "weak_lookup",
    }
    bindings: list[dict[str, Any]] = []
    for imported in imports:
        ordinal = imported["library_ordinal"]
        symbol_name = imported.get("symbol_name")
        binding: dict[str, Any] = {
            "import_index": imported["index"],
            "library_ordinal": ordinal,
            "symbol_name": symbol_name,
            "weak_import": imported["weak_import"],
            "addend": imported["addend"],
        }
        if symbol_name is None:
            binding.update(scope="unknown", status="symbol_name_unavailable")
        elif ordinal == 0:
            local_export = exports_by_name.get(symbol_name)
            binding.update(
                scope="self",
                status="matched_self_export" if local_export is not None else "self_export_not_found",
            )
            if local_export is not None:
                binding["export"] = local_export
        elif ordinal in special_ordinals:
            binding.update(scope=special_ordinals[ordinal], status="runtime_lookup_required")
        elif ordinal > 0:
            dependency_index = ordinal - 1
            binding["dependency_index"] = dependency_index
            if dependency_index < len(dylibs):
                binding.update(
                    scope="dependency",
                    dependency_path=dylibs[dependency_index],
                    status="external_dependency_not_loaded",
                )
            else:
                binding.update(scope="dependency", status="dependency_ordinal_out_of_range")
        else:
            binding.update(scope="unknown", status="unsupported_special_ordinal")
        bindings.append(binding)
    return bindings


def _parse_thin(data: bytes, max_commands: int) -> ThinImage:
    _need(data, 0, 4, "Mach-O magic")
    magic = data[:4]
    if magic not in THIN_MAGICS:
        raise MachOParseError("unrecognized thin Mach-O magic")
    endian, is_64 = THIN_MAGICS[magic]
    header_size = 32 if is_64 else 28
    _need(data, 0, header_size, "Mach-O header")
    if is_64:
        values = struct.unpack_from(endian + "IiiIIIII", data, 0)
        _, cpu_type, cpu_subtype, file_type, ncmds, sizeofcmds, flags, reserved = values
    else:
        values = struct.unpack_from(endian + "IiiIIII", data, 0)
        _, cpu_type, cpu_subtype, file_type, ncmds, sizeofcmds, flags = values
        reserved = None

    if ncmds > max_commands:
        raise MachOParseError(f"load-command count exceeds limit ({max_commands})")
    command_start = header_size
    _need(data, command_start, sizeofcmds, "load-command area")
    command_end = command_start + sizeofcmds
    cursor = command_start
    commands: list[LoadCommand] = []
    segments: list[Segment] = []
    dylibs: list[str] = []
    rpaths: list[str] = []
    build_version = None
    symtab: tuple[int, int, int, int] | None = None

    for index in range(ncmds):
        _need(data, cursor, 8, f"load command {index} header")
        cmd, cmdsize = struct.unpack_from(endian + "II", data, cursor)
        if cmdsize < 8 or cmdsize % 4:
            raise MachOParseError(f"load command {index} has invalid cmdsize or alignment")
        if cursor + cmdsize > command_end:
            raise MachOParseError(f"load command {index} exceeds sizeofcmds")
        details: dict[str, Any] = {}
        base_cmd = cmd & 0x7FFFFFFF
        name = COMMAND_NAMES.get(cmd, COMMAND_NAMES.get(base_cmd, f"UNKNOWN_0x{cmd:08x}"))

        if base_cmd in DYLIB_COMMANDS:
            if cmdsize < 24:
                raise MachOParseError(f"{name} is shorter than its fixed structure")
            name_offset = struct.unpack_from(endian + "I", data, cursor + 8)[0]
            if name_offset < 24 or name_offset >= cmdsize:
                raise MachOParseError(f"{name} has an invalid name offset")
            dylib_name = _cstring(data, cursor + name_offset, cursor + cmdsize, name)
            details["path"] = dylib_name
            if base_cmd != 0xD:
                dylibs.append(dylib_name)

        elif cmd == 0x8000001C:
            if cmdsize < 12:
                raise MachOParseError("LC_RPATH is shorter than its fixed structure")
            path_offset = struct.unpack_from(endian + "I", data, cursor + 8)[0]
            if path_offset < 12 or path_offset >= cmdsize:
                raise MachOParseError("LC_RPATH has an invalid path offset")
            path = _cstring(data, cursor + path_offset, cursor + cmdsize, "LC_RPATH")
            details["path"] = path
            rpaths.append(path)

        elif cmd == 0x2:
            if cmdsize < 24:
                raise MachOParseError("LC_SYMTAB is shorter than its fixed structure")
            if symtab is not None:
                raise MachOParseError("multiple LC_SYMTAB commands are not supported")
            symoff, nsyms, stroff, strsize = struct.unpack_from(endian + "IIII", data, cursor + 8)
            symtab = (symoff, nsyms, stroff, strsize)
            details.update(symbol_offset=symoff, symbol_count=nsyms, string_offset=stroff, string_size=strsize)

        elif cmd in {0x22, 0x80000022}:
            if cmdsize < 48:
                raise MachOParseError(f"{name} is shorter than its fixed structure")
            fields = struct.unpack_from(endian + "10I", data, cursor + 8)
            stream_names = ("rebase", "bind", "weak_bind", "lazy_bind", "export")
            streams = {}
            for stream_index, stream_name in enumerate(stream_names):
                stream_offset, stream_size = fields[stream_index * 2:stream_index * 2 + 2]
                if stream_size:
                    _need(data, stream_offset, stream_size, f"{name} {stream_name} stream")
                streams[stream_name] = {"offset": stream_offset, "size": stream_size}
            for stream_name, stream_info in streams.items():
                stream_size = stream_info["size"]
                if not stream_size:
                    continue
                stream_data = data[stream_info["offset"]:stream_info["offset"] + stream_size]
                if stream_name in {"rebase", "bind", "weak_bind", "lazy_bind"}:
                    stream_info["operations"] = _decode_dyld_stream(stream_data, stream_name)
                elif stream_name == "export":
                    stream_info["symbols"] = _parse_export_trie(stream_data)
            details["streams"] = streams

        elif cmd in {0x80000033, 0x80000034}:
            if cmdsize < 16:
                raise MachOParseError(f"{name} is shorter than its fixed structure")
            data_offset, data_size = struct.unpack_from(endian + "II", data, cursor + 8)
            _need(data, data_offset, data_size, f"{name} payload")
            details.update(data_offset=data_offset, data_size=data_size)
            if cmd == 0x80000033:
                export_data = data[data_offset:data_offset + data_size]
                details["exports"] = _parse_export_trie(export_data)
            if cmd == 0x80000034:
                if data_size < 28:
                    raise MachOParseError("chained-fixups payload is shorter than its header")
                version, starts_offset, imports_offset, symbols_offset, imports_count, imports_format, symbols_format = struct.unpack_from(
                    endian + "7I", data, data_offset
                )
                if version != 0:
                    raise MachOParseError(f"unsupported chained-fixups version ({version})")
                if imports_format not in {1, 2, 3}:
                    raise MachOParseError(f"unsupported chained-fixups imports format ({imports_format})")
                for relative_offset, label in (
                    (starts_offset, "starts"), (imports_offset, "imports"), (symbols_offset, "symbols")
                ):
                    if relative_offset < 28 or relative_offset >= data_size:
                        raise MachOParseError(f"chained-fixups {label} offset is outside its payload")
                payload = data[data_offset:data_offset + data_size]
                chained_imports = _parse_chained_imports(
                    payload, imports_offset, symbols_offset, imports_count,
                    imports_format, symbols_format, endian,
                )
                chained_starts = _parse_chained_starts(payload, starts_offset, endian)
                details["chained_fixups"] = {
                    "version": version, "starts_offset": starts_offset,
                    "imports_offset": imports_offset, "symbols_offset": symbols_offset,
                    "imports_count": imports_count, "imports_format": imports_format,
                    "symbols_format": symbols_format, "imports": chained_imports["imports"],
                    "symbols_supported": chained_imports["symbols_supported"],
                    "segments": chained_starts,
                }

        elif cmd == 0x32:
            if cmdsize < 24:
                raise MachOParseError("LC_BUILD_VERSION is shorter than its fixed structure")
            platform, minos, sdk, ntools = struct.unpack_from(endian + "IIII", data, cursor + 8)
            if 24 + ntools * 8 > cmdsize:
                raise MachOParseError("LC_BUILD_VERSION tool list exceeds command size")
            details.update(platform=platform, min_os=minos, sdk=sdk, tool_count=ntools)
            build_version = {"platform": platform, "min_os": minos, "sdk": sdk, "tool_count": ntools}

        elif cmd == 0x1:
            if cmdsize < 56:
                raise MachOParseError("LC_SEGMENT is shorter than its fixed structure")
            segname = data[cursor + 8:cursor + 24].split(b"\0", 1)[0].decode("ascii", "replace")
            vmaddr, vmsize, fileoff, filesize, maxprot, initprot, nsects, _ = struct.unpack_from(
                endian + "IIIIIIII", data, cursor + 24
            )
            if 56 + nsects * 68 > cmdsize:
                raise MachOParseError("32-bit segment section table exceeds command size")
            _need(data, fileoff, filesize, f"segment {segname} file range")
            sections = []
            for section_index in range(nsects):
                section_offset = cursor + 56 + section_index * 68
                sectname = data[section_offset:section_offset + 16].split(b"\0", 1)[0].decode("ascii", "replace")
                section_segment = data[section_offset + 16:section_offset + 32].split(b"\0", 1)[0].decode("ascii", "replace")
                address, section_size, data_offset, alignment, relocation_offset, relocation_count, section_flags, _, _ = struct.unpack_from(
                    endian + "IIIIIIIII", data, section_offset + 32
                )
                _validate_section_layout(address, section_size, alignment, vmaddr, vmsize, f"section {sectname}")
                section_type = section_flags & 0xFF
                if section_type not in {1, 0xC, 0x12} and section_size:
                    _need_in_segment(data, data_offset, section_size, fileoff, filesize, f"section {sectname} file range")
                if relocation_count:
                    _need(data, relocation_offset, relocation_count * 8, f"section {sectname} relocation table")
                sections.append(Section(sectname, section_segment, address, section_size, data_offset, alignment, section_flags, relocation_offset, relocation_count))
            segments.append(Segment(segname, vmaddr, vmsize, fileoff, filesize, maxprot, initprot, nsects, sections))
            details.update(segment=segname, section_count=nsects)

        elif cmd == 0x19:
            if cmdsize < 72:
                raise MachOParseError("LC_SEGMENT_64 is shorter than its fixed structure")
            segname = data[cursor + 8:cursor + 24].split(b"\0", 1)[0].decode("ascii", "replace")
            vmaddr, vmsize, fileoff, filesize, maxprot, initprot, nsects, _ = struct.unpack_from(
                endian + "QQQQIIII", data, cursor + 24
            )
            if 72 + nsects * 80 > cmdsize:
                raise MachOParseError("64-bit segment section table exceeds command size")
            _need(data, fileoff, filesize, f"segment {segname} file range")
            sections = []
            for section_index in range(nsects):
                section_offset = cursor + 72 + section_index * 80
                sectname = data[section_offset:section_offset + 16].split(b"\0", 1)[0].decode("ascii", "replace")
                section_segment = data[section_offset + 16:section_offset + 32].split(b"\0", 1)[0].decode("ascii", "replace")
                address, section_size, data_offset, alignment, relocation_offset, relocation_count, section_flags, _, _, _ = struct.unpack_from(
                    endian + "QQIIIIIIII", data, section_offset + 32
                )
                _validate_section_layout(address, section_size, alignment, vmaddr, vmsize, f"section {sectname}")
                section_type = section_flags & 0xFF
                if section_type not in {1, 0xC, 0x12} and section_size:
                    _need_in_segment(data, data_offset, section_size, fileoff, filesize, f"section {sectname} file range")
                if relocation_count:
                    _need(data, relocation_offset, relocation_count * 8, f"section {sectname} relocation table")
                sections.append(Section(sectname, section_segment, address, section_size, data_offset, alignment, section_flags, relocation_offset, relocation_count))
            segments.append(Segment(segname, vmaddr, vmsize, fileoff, filesize, maxprot, initprot, nsects, sections))
            details.update(segment=segname, section_count=nsects)

        commands.append(LoadCommand(cmd, name, cmdsize, details))
        cursor += cmdsize

    if cursor != command_end:
        raise MachOParseError("load-command sizes do not match sizeofcmds")

    # Build a symbol-name index from either supported export-trie load-command source.
    exports_by_name: dict[str, dict[str, Any]] = {}
    for export_command in commands:
        direct_exports = export_command.details.get("exports", [])
        dyld_info_exports = export_command.details.get("streams", {}).get("export", {}).get("symbols", [])
        for export_record in direct_exports + dyld_info_exports:
            exports_by_name.setdefault(export_record["name"], export_record)

    # Attach static import lookup hints after dependency and export metadata are complete.
    for command in commands:
        chained = command.details.get("chained_fixups")
        if chained:
            chained["import_bindings"] = _build_chained_import_binding_hints(
                chained["imports"], dylibs, exports_by_name
            )

    # Resolve starts-in-image segment indices only after every segment command is known.
    for command in commands:
        chained = command.details.get("chained_fixups")
        if not chained:
            continue
        for starts_info in chained["segments"]:
            if not starts_info.get("present") or starts_info.get("pointer_format") not in {1, 2, 6, 9, 12, 13}:
                continue
            first_words, decoded_chains = _read_chained_ptr_64_page_starts(
                data, segments, starts_info, endian
            )
            starts_info["page_start_words"] = first_words
            starts_info["page_start_chains_decoded"] = decoded_chains
            starts_info["page_start_words_supported"] = True

    symbols: list[Symbol] = []
    if symtab is not None:
        symoff, nsyms, stroff, strsize = symtab
        entry_size = 16 if is_64 else 12
        _need(data, symoff, nsyms * entry_size, "symbol table")
        _need(data, stroff, strsize, "symbol string table")
        for symbol_index in range(nsyms):
            entry_offset = symoff + symbol_index * entry_size
            if is_64:
                string_index, symbol_type, section_index, description, value = struct.unpack_from(endian + "IBBHQ", data, entry_offset)
            else:
                string_index, symbol_type, section_index, description, value = struct.unpack_from(endian + "IBBHI", data, entry_offset)
            if string_index >= strsize:
                raise MachOParseError(f"symbol {symbol_index} has an invalid string-table index")
            symbol_name = "" if string_index == 0 else _cstring(data, stroff + string_index, stroff + strsize, "symbol")
            symbols.append(Symbol(symbol_name, symbol_type, section_index, description, value))

    return ThinImage(
        format="Mach-O 64-bit" if is_64 else "Mach-O 32-bit",
        endian="little" if endian == "<" else "big",
        cpu_type=cpu_type,
        cpu_subtype=cpu_subtype,
        file_type=file_type,
        file_type_name=FILE_TYPES.get(file_type, f"UNKNOWN_{file_type}"),
        command_count=ncmds,
        command_bytes=sizeofcmds,
        flags=flags,
        reserved=reserved,
        commands=commands,
        segments=segments,
        symbols=symbols,
        dylibs=dylibs,
        rpaths=rpaths,
        build_version=build_version,
    )


def parse_macho(data: bytes, *, max_commands: int = 100_000, max_architectures: int = 128) -> MachOFile:
    """Parse a Mach-O or FAT Mach-O byte string without executing it."""
    if not isinstance(data, bytes):
        raise TypeError("data must be bytes")
    if not isinstance(max_commands, int) or isinstance(max_commands, bool) or max_commands < 0:
        raise ValueError("max_commands must be a non-negative integer")
    if not isinstance(max_architectures, int) or isinstance(max_architectures, bool) or max_architectures < 1:
        raise ValueError("max_architectures must be a positive integer")
    _need(data, 0, 4, "file magic")
    magic = data[:4]

    if magic in THIN_MAGICS:
        return MachOFile("thin", [FatSlice(0, 0, 0, len(data), 0, _parse_thin(data, max_commands))])

    if magic not in FAT_MAGICS:
        raise MachOParseError("file is not a supported Mach-O or FAT Mach-O binary")

    endian, is_64 = FAT_MAGICS[magic]
    _need(data, 0, 8, "FAT header")
    architecture_count = struct.unpack_from(endian + "I", data, 4)[0]
    if architecture_count == 0 or architecture_count > max_architectures:
        raise MachOParseError(f"invalid FAT architecture count ({architecture_count})")

    record_size = 32 if is_64 else 20
    table_size = architecture_count * record_size
    _need(data, 8, table_size, "FAT architecture table")
    slices: list[FatSlice] = []
    slice_ranges: list[tuple[int, int]] = []

    for index in range(architecture_count):
        offset = 8 + index * record_size
        if is_64:
            cpu_type, cpu_subtype, slice_offset, slice_size, align, reserved = struct.unpack_from(
                endian + "iiQQII", data, offset
            )
            max_alignment_exponent = 63
            if reserved != 0:
                raise MachOParseError(f"FAT slice {index} has a non-zero reserved field")
        else:
            cpu_type, cpu_subtype, slice_offset, slice_size, align = struct.unpack_from(
                endian + "iiIII", data, offset
            )
            max_alignment_exponent = 31
        if align > max_alignment_exponent:
            raise MachOParseError(f"FAT slice {index} has an invalid alignment exponent")
        if slice_size == 0:
            raise MachOParseError(f"FAT slice {index} has an empty data range")
        if slice_offset % (1 << align):
            raise MachOParseError(f"FAT slice {index} offset does not satisfy its declared alignment")
        if slice_offset < 8 + table_size:
            raise MachOParseError(f"FAT slice {index} overlaps its architecture table")
        slice_end = slice_offset + slice_size
        for previous_start, previous_end in slice_ranges:
            if slice_offset < previous_end and previous_start < slice_end:
                raise MachOParseError(f"FAT slice {index} overlaps another architecture slice")
        _need(data, slice_offset, slice_size, f"FAT slice {index}")
        slice_ranges.append((slice_offset, slice_end))
        image_data = data[slice_offset:slice_offset + slice_size]
        image = _parse_thin(image_data, max_commands)
        if image.cpu_type != cpu_type or image.cpu_subtype != cpu_subtype:
            raise MachOParseError(f"FAT slice {index} CPU metadata does not match its inner header")
        slices.append(FatSlice(cpu_type, cpu_subtype, slice_offset, slice_size, align, image))

    return MachOFile("fat64" if is_64 else "fat32", slices)


def parse_file(path: str | Path, *, max_file_size: int = 512 * 1024 * 1024) -> MachOFile:
    """Read and parse a bounded file. The file is never executed."""
    if not isinstance(max_file_size, int) or isinstance(max_file_size, bool) or max_file_size < 0:
        raise ValueError("max_file_size must be a non-negative integer")
    file_path = Path(path)
    size = file_path.stat().st_size
    if size > max_file_size:
        raise MachOParseError(f"file exceeds configured size limit ({max_file_size} bytes)")
    return parse_macho(file_path.read_bytes())


def _main() -> int:
    parser = argparse.ArgumentParser(description="Read-only Mach-O metadata inspector")
    parser.add_argument("path", help="Mach-O or FAT Mach-O file to inspect")
    args = parser.parse_args()
    try:
        result = parse_file(args.path)
    except (OSError, MachOParseError) as exc:
        print(json.dumps({"error": str(exc)}, ensure_ascii=False), file=sys.stderr)
        return 2
    print(json.dumps(asdict(result), ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(_main())
