"""Normalize chained rebase targets into explicit static coordinate spaces.

The module reconstructs image-relative or shared-cache-relative target offsets
from already-decoded pointer metadata. It never computes a loaded-process
address, applies an ASLR slide, signs/authenticates a pointer, or mutates bytes.
"""
from __future__ import annotations

from typing import Any

from xcodebridge.macho import ThinImage

UINT64_MAX = (1 << 64) - 1
UINT56_MAX = (1 << 56) - 1

# (unauthenticated target kind, unauthenticated width, authenticated width)
_TARGET_FORMATS = {
    1: ("vm_address", 43, 32),       # DYLD_CHAINED_PTR_ARM64E
    2: ("vm_address", 36, None),     # DYLD_CHAINED_PTR_64
    6: ("vm_offset", 36, None),      # DYLD_CHAINED_PTR_64_OFFSET
    9: ("vm_offset", 43, 32),        # DYLD_CHAINED_PTR_ARM64E_USERLAND
    12: ("vm_offset", 43, 32),       # DYLD_CHAINED_PTR_ARM64E_USERLAND24
    13: ("shared_cache_offset", 34, 34),  # ARM64E_SHARED_CACHE
}


def _is_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def _preferred_load_address(image: ThinImage) -> tuple[int | None, str | None]:
    """Return dyld's __TEXT-based preferred load address, if unambiguous."""
    text_segments = [segment for segment in image.segments if segment.name == "__TEXT"]
    if not text_segments:
        return None, "preferred_load_address_missing"
    if len(text_segments) != 1:
        return None, "preferred_load_address_ambiguous"
    value = text_segments[0].vm_address
    if not _is_int(value) or value < 0 or value > UINT64_MAX:
        return None, "preferred_load_address_invalid"
    return value, None


def calculate_chained_rebase_targets(
    image: ThinImage,
    plan: dict[str, Any],
) -> dict[str, Any]:
    """Normalize rebase target words without constructing runtime addresses.

    DYLD_CHAINED_PTR_64 and plain ARM64E store a preferred VM address, so their
    low target field is reduced by the image's __TEXT preferred load address.
    64_OFFSET and ARM64E_USERLAND variants already store image-relative offsets.
    Authenticated ARM64E rebases store a runtime offset from the image base.
    ARM64E_SHARED_CACHE targets stay in the shared-cache coordinate space.
    """
    if not isinstance(image, ThinImage):
        raise TypeError("image must be a parsed ThinImage")
    if not isinstance(plan, dict):
        raise TypeError("plan must be a chained fixup plan dictionary")
    entries = plan.get("entries")
    if not isinstance(entries, list):
        raise ValueError("plan entries must be a list")

    preferred_load_address, preferred_address_error = _preferred_load_address(image)
    results: list[dict[str, Any]] = []
    calculated_count = 0
    invalid_count = 0
    unsupported_count = 0
    skipped_count = 0

    for entry_index, entry in enumerate(entries):
        if not isinstance(entry, dict):
            results.append({
                "entry_index": entry_index,
                "status": "entry_metadata_invalid",
                "runtime_address_available": False,
            })
            invalid_count += 1
            continue

        pointer_format = entry.get("pointer_format")
        result: dict[str, Any] = {
            "entry_index": entry_index,
            "command_index": entry.get("command_index"),
            "chain_index": entry.get("chain_index"),
            "word_index": entry.get("word_index"),
            "pointer_format": pointer_format,
            "status": "not_a_rebase_entry",
            "runtime_address_available": False,
            "aslr_slide_applied": False,
            "pointer_authentication_performed": False,
        }
        if entry.get("kind") != "rebase":
            results.append(result)
            skipped_count += 1
            continue

        decoded = entry.get("rebase")
        if not isinstance(decoded, dict):
            result["status"] = "rebase_metadata_missing"
            results.append(result)
            invalid_count += 1
            continue

        if not _is_int(pointer_format):
            result["status"] = "pointer_format_invalid"
            results.append(result)
            invalid_count += 1
            continue
        if pointer_format not in _TARGET_FORMATS:
            result["status"] = "unsupported_rebase_pointer_format"
            results.append(result)
            unsupported_count += 1
            continue

        decoded_format = decoded.get("pointer_format", pointer_format)
        if not _is_int(decoded_format) or decoded_format != pointer_format:
            result["status"] = "pointer_format_mismatch"
            results.append(result)
            invalid_count += 1
            continue

        if pointer_format in {1, 9, 12, 13}:
            authenticated = decoded.get("authenticated")
            if not isinstance(authenticated, bool):
                result["status"] = "authentication_flag_invalid"
                results.append(result)
                invalid_count += 1
                continue
        else:
            authenticated = decoded.get("authenticated", False)
            if not isinstance(authenticated, bool) or authenticated:
                result["status"] = "unexpected_authentication_flag"
                results.append(result)
                invalid_count += 1
                continue

        unauth_kind, unauth_width, auth_width = _TARGET_FORMATS[pointer_format]
        expected_kind = (
            "runtime_offset" if authenticated and pointer_format in {1, 9, 12}
            else "shared_cache_offset" if pointer_format == 13
            else unauth_kind
        )
        if decoded.get("target_kind") != expected_kind:
            result["status"] = "target_kind_mismatch"
            result["expected_target_kind"] = expected_kind
            result["actual_target_kind"] = decoded.get("target_kind")
            results.append(result)
            invalid_count += 1
            continue

        target = decoded.get("target")
        width = auth_width if authenticated else unauth_width
        if (
            not _is_int(target)
            or target < 0
            or target >= (1 << width)
        ):
            result["status"] = "target_field_out_of_range"
            result["target_width_bits"] = width
            results.append(result)
            invalid_count += 1
            continue

        if pointer_format in {2, 6} and decoded.get("reserved_is_zero") is False:
            result["status"] = "reserved_bits_nonzero"
            results.append(result)
            invalid_count += 1
            continue
        if pointer_format == 13 and not authenticated and decoded.get("unused_is_zero") is False:
            result["status"] = "reserved_bits_nonzero"
            results.append(result)
            invalid_count += 1
            continue

        top_byte: int | None = None
        if not authenticated:
            top_byte = decoded.get("high8")
            if not _is_int(top_byte) or not 0 <= top_byte <= 0xFF:
                result["status"] = "high8_field_invalid"
                results.append(result)
                invalid_count += 1
                continue

        if pointer_format in {1, 2} and not authenticated:
            if preferred_address_error is not None:
                result["status"] = preferred_address_error
                results.append(result)
                invalid_count += 1
                continue
            assert preferred_load_address is not None
            if target < preferred_load_address:
                result["status"] = "preferred_address_subtraction_underflow"
                result["preferred_load_address"] = preferred_load_address
                result["encoded_vm_address"] = target
                results.append(result)
                invalid_count += 1
                continue
            target_offset = target - preferred_load_address
            result["preferred_load_address"] = preferred_load_address
            result["encoded_vm_address"] = target
        else:
            # 64_OFFSET, ARM64E_USERLAND, authenticated ARM64E, and shared-cache
            # formats already encode an offset in their own coordinate space.
            target_offset = target

        if target_offset > UINT56_MAX:
            result["status"] = "target_offset_out_of_range"
            results.append(result)
            invalid_count += 1
            continue

        authentication_metadata: dict[str, Any] | None = None
        if authenticated:
            diversity = decoded.get("diversity")
            address_diversity = decoded.get("address_diversity")
            if (
                not _is_int(diversity) or not 0 <= diversity <= 0xFFFF
                or not isinstance(address_diversity, bool)
            ):
                result["status"] = "authentication_metadata_invalid"
                results.append(result)
                invalid_count += 1
                continue
            if pointer_format == 13:
                key_is_data = decoded.get("key_is_data")
                if not isinstance(key_is_data, bool):
                    result["status"] = "authentication_metadata_invalid"
                    results.append(result)
                    invalid_count += 1
                    continue
                authentication_metadata = {
                    "diversity": diversity,
                    "address_diversity": address_diversity,
                    "key_is_data": key_is_data,
                }
            else:
                key = decoded.get("key")
                if not _is_int(key) or not 0 <= key <= 3:
                    result["status"] = "authentication_metadata_invalid"
                    results.append(result)
                    invalid_count += 1
                    continue
                authentication_metadata = {
                    "diversity": diversity,
                    "address_diversity": address_diversity,
                    "key": key,
                }

        if pointer_format == 13:
            shared_cache_offset = target_offset
            if top_byte is not None:
                shared_cache_offset_with_high8 = (top_byte << 56) | shared_cache_offset
            else:
                shared_cache_offset_with_high8 = shared_cache_offset
            result.update({
                "status": "shared_cache_target_metadata_available",
                "target_coordinate_space": "shared_cache_relative",
                "shared_cache_offset": shared_cache_offset,
                "high8": top_byte,
                "shared_cache_offset_with_high8": shared_cache_offset_with_high8,
            })
        else:
            image_relative_vm_offset = target_offset
            if top_byte is not None:
                image_relative_with_high8 = (top_byte << 56) | image_relative_vm_offset
            else:
                image_relative_with_high8 = image_relative_vm_offset
            result.update({
                "status": "image_relative_target_metadata_available",
                "target_coordinate_space": "image_relative",
                "image_relative_vm_offset": image_relative_vm_offset,
                "high8": top_byte,
                "image_relative_vm_offset_with_high8": image_relative_with_high8,
            })

        result.update({
            "authenticated": authenticated,
            "raw_target_field": target,
            "authentication_metadata": authentication_metadata,
            "runtime_address_available": False,
            "aslr_slide_applied": False,
            "pointer_authentication_performed": False,
        })
        results.append(result)
        calculated_count += 1

    return {
        "version": 1,
        "mode": "static_rebase_target_normalization_only",
        "runtime_addresses_computed": False,
        "aslr_slide_applied": False,
        "pointer_authentication_performed": False,
        "entry_count": len(entries),
        "calculated_count": calculated_count,
        "invalid_count": invalid_count,
        "unsupported_count": unsupported_count,
        "skipped_count": skipped_count,
        "entries": results,
    }
