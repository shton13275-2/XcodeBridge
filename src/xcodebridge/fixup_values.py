"""Compute static chained-bind addends without resolving pointer values.

This module performs only the arithmetic defined by the on-disk pointer and
import records. It does not resolve a live symbol address, apply an ASLR slide,
authenticate a pointer, write memory, or execute code.
"""
from __future__ import annotations

from typing import Any

SIGNED_64_MIN = -(1 << 63)
SIGNED_64_MAX = (1 << 63) - 1

# DYLD_CHAINED_PTR_64 and _64_OFFSET store an unsigned 8-bit inline addend.
_UNSIGNED_8_FORMATS = {2, 6}
# ARM64E, ARM64E_USERLAND and ARM64E_USERLAND24 use a signed 19-bit addend
# only in unauthenticated bind words. Authenticated bind words have no field.
_ARM64E_FORMATS = {1, 9, 12}


def calculate_chained_bind_addends(plan: dict[str, Any]) -> dict[str, Any]:
    """Return per-bind combined addends from a metadata-only fixup plan.

    The pointer addend and import-table addend are independently validated
    before summation. For authenticated ARM64E binds, the pointer addend is
    defined as zero because that pointer layout has no embedded addend field.
    Non-bind entries remain visible but are not evaluated.
    """
    if not isinstance(plan, dict):
        raise TypeError("plan must be a chained fixup plan dictionary")
    entries = plan.get("entries")
    if not isinstance(entries, list):
        raise ValueError("plan entries must be a list")

    results: list[dict[str, Any]] = []
    calculated_count = 0
    invalid_count = 0
    skipped_count = 0

    for entry_index, entry in enumerate(entries):
        if not isinstance(entry, dict):
            results.append({"entry_index": entry_index, "status": "entry_metadata_invalid"})
            invalid_count += 1
            continue

        result: dict[str, Any] = {
            "entry_index": entry_index,
            "command_index": entry.get("command_index"),
            "chain_index": entry.get("chain_index"),
            "word_index": entry.get("word_index"),
            "pointer_format": entry.get("pointer_format"),
            "import_index": entry.get("import_index"),
            "status": "not_a_bind_entry",
            "combined_addend_available": False,
            "runtime_symbol_address_available": False,
        }
        if entry.get("kind") != "bind":
            results.append(result)
            skipped_count += 1
            continue

        pointer_format = entry.get("pointer_format")
        if isinstance(pointer_format, bool) or not isinstance(pointer_format, int):
            result["status"] = "pointer_format_invalid"
            results.append(result)
            invalid_count += 1
            continue

        pointer_authenticated = entry.get("pointer_authenticated", False)
        if not isinstance(pointer_authenticated, bool):
            result["status"] = "pointer_authentication_metadata_invalid"
            results.append(result)
            invalid_count += 1
            continue

        pointer_addend = entry.get("pointer_addend")
        if pointer_format in _UNSIGNED_8_FORMATS:
            if pointer_authenticated:
                result["status"] = "unexpected_authenticated_64_bind"
                results.append(result)
                invalid_count += 1
                continue
            if (
                isinstance(pointer_addend, bool)
                or not isinstance(pointer_addend, int)
                or not 0 <= pointer_addend <= 0xFF
            ):
                result["status"] = "pointer_addend_out_of_range"
                results.append(result)
                invalid_count += 1
                continue
            effective_pointer_addend = pointer_addend
            pointer_addend_encoding = "unsigned_8"
        elif pointer_format in _ARM64E_FORMATS:
            if pointer_authenticated:
                if pointer_addend is not None:
                    result["status"] = "authenticated_bind_has_embedded_addend"
                    results.append(result)
                    invalid_count += 1
                    continue
                effective_pointer_addend = 0
                pointer_addend_encoding = "no_embedded_addend_authenticated"
            else:
                if (
                    isinstance(pointer_addend, bool)
                    or not isinstance(pointer_addend, int)
                    or not -(1 << 18) <= pointer_addend <= (1 << 18) - 1
                ):
                    result["status"] = "pointer_addend_out_of_range"
                    results.append(result)
                    invalid_count += 1
                    continue
                effective_pointer_addend = pointer_addend
                pointer_addend_encoding = "signed_19"
        else:
            result["status"] = "unsupported_bind_pointer_format"
            results.append(result)
            skipped_count += 1
            continue

        imported = entry.get("import")
        if not isinstance(imported, dict):
            result["status"] = "import_record_missing"
            results.append(result)
            invalid_count += 1
            continue

        plan_import_index = entry.get("import_index")
        record_import_index = imported.get("index")
        if (
            isinstance(plan_import_index, int) and not isinstance(plan_import_index, bool)
            and isinstance(record_import_index, int) and not isinstance(record_import_index, bool)
            and plan_import_index != record_import_index
        ):
            result["status"] = "import_record_index_mismatch"
            results.append(result)
            invalid_count += 1
            continue

        import_addend = entry.get("import_addend")
        record_addend = imported.get("addend")
        if (
            isinstance(import_addend, bool) or not isinstance(import_addend, int)
            or isinstance(record_addend, bool) or not isinstance(record_addend, int)
            or import_addend != record_addend
            or not SIGNED_64_MIN <= import_addend <= SIGNED_64_MAX
        ):
            result["status"] = "import_addend_invalid_or_inconsistent"
            results.append(result)
            invalid_count += 1
            continue

        combined_addend = effective_pointer_addend + import_addend
        if not SIGNED_64_MIN <= combined_addend <= SIGNED_64_MAX:
            result["status"] = "combined_addend_overflow"
            results.append(result)
            invalid_count += 1
            continue

        result.update({
            "status": "combined_addend_available",
            "combined_addend_available": True,
            "pointer_addend": pointer_addend,
            "effective_pointer_addend": effective_pointer_addend,
            "pointer_addend_encoding": pointer_addend_encoding,
            "import_addend": import_addend,
            "combined_addend": combined_addend,
            "symbol_metadata_available": bool(entry.get("symbol_metadata_available", False)),
            "addend_application_mode": "arithmetic_only_not_applied",
        })
        results.append(result)
        calculated_count += 1

    return {
        "version": 1,
        "mode": "static_bind_addend_calculation_only",
        "addends_applied": False,
        "runtime_addresses_computed": False,
        "entry_count": len(entries),
        "calculated_count": calculated_count,
        "invalid_count": invalid_count,
        "skipped_count": skipped_count,
        "entries": results,
    }
