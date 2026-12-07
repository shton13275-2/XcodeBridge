"""Map planned chained-fixup sites into validated image-relative coordinates.

This module validates file/segment/page relationships and reports an
image-relative VM offset. It does not compute a slid runtime address or mutate
the input plan or image.
"""
from __future__ import annotations

from typing import Any

from xcodebridge.macho import ThinImage

UINT64_MAX = (1 << 64) - 1
POINTER_SIZE = 8


def map_chained_fixup_locations(
    image: ThinImage,
    plan: dict[str, Any],
) -> dict[str, Any]:
    """Validate planned fixup locations and map them to image-relative VM offsets.

    The image-relative VM offset is the starts-in-segment image offset plus the
    page-relative pointer offset. It is not a preferred VM address or a
    slide-adjusted runtime address.
    """
    if not isinstance(image, ThinImage):
        raise TypeError("image must be a parsed ThinImage")
    if not isinstance(plan, dict):
        raise TypeError("plan must be a chained fixup plan dictionary")
    entries = plan.get("entries")
    if not isinstance(entries, list):
        raise ValueError("plan entries must be a list")

    starts_by_key: dict[tuple[int, int], dict[str, Any]] = {}
    for command_index, command in enumerate(image.commands):
        chained = command.details.get("chained_fixups")
        if not isinstance(chained, dict):
            continue
        starts_segments = chained.get("segments", [])
        if not isinstance(starts_segments, list):
            continue
        for starts_info in starts_segments:
            if not isinstance(starts_info, dict):
                continue
            segment_index = starts_info.get("segment_index")
            if isinstance(segment_index, int) and not isinstance(segment_index, bool):
                starts_by_key[(command_index, segment_index)] = starts_info

    mappings: list[dict[str, Any]] = []
    mapped_count = 0
    invalid_count = 0

    for entry_index, entry in enumerate(entries):
        if not isinstance(entry, dict):
            mappings.append({
                "entry_index": entry_index,
                "status": "entry_metadata_invalid",
            })
            invalid_count += 1
            continue

        command_index = entry.get("command_index")
        location = entry.get("location")
        if isinstance(command_index, bool) or not isinstance(command_index, int) or not isinstance(location, dict):
            mappings.append({
                "entry_index": entry_index,
                "status": "location_metadata_incomplete",
            })
            invalid_count += 1
            continue

        segment_index = location.get("segment_index")
        page_index = location.get("page_index")
        page_offset = location.get("page_offset")
        file_offset = location.get("file_offset")
        integer_fields = (segment_index, page_index, page_offset, file_offset)
        if any(isinstance(value, bool) or not isinstance(value, int) or value < 0 for value in integer_fields):
            mappings.append({
                "entry_index": entry_index,
                "status": "location_metadata_invalid",
            })
            invalid_count += 1
            continue

        if segment_index >= len(image.segments):
            mappings.append({
                "entry_index": entry_index,
                "status": "segment_index_out_of_range",
                "segment_index": segment_index,
            })
            invalid_count += 1
            continue

        starts_info = starts_by_key.get((command_index, segment_index))
        if starts_info is None:
            mappings.append({
                "entry_index": entry_index,
                "status": "segment_starts_metadata_missing",
                "segment_index": segment_index,
            })
            invalid_count += 1
            continue

        page_size = starts_info.get("page_size")
        segment_offset = starts_info.get("segment_offset")
        if (
            isinstance(page_size, bool) or not isinstance(page_size, int) or page_size <= 0
            or isinstance(segment_offset, bool) or not isinstance(segment_offset, int) or segment_offset < 0
        ):
            mappings.append({
                "entry_index": entry_index,
                "status": "segment_coordinate_metadata_invalid",
                "segment_index": segment_index,
            })
            invalid_count += 1
            continue

        page_count = starts_info.get("page_count")
        if (
            isinstance(page_count, int) and not isinstance(page_count, bool)
            and (page_count < 0 or page_index >= page_count)
        ):
            mappings.append({
                "entry_index": entry_index,
                "status": "page_index_out_of_range",
                "segment_index": segment_index,
                "page_index": page_index,
                "page_count": page_count,
            })
            invalid_count += 1
            continue

        if page_offset + POINTER_SIZE > page_size:
            mappings.append({
                "entry_index": entry_index,
                "status": "pointer_crosses_page_boundary",
                "segment_index": segment_index,
                "page_index": page_index,
                "page_offset": page_offset,
            })
            invalid_count += 1
            continue

        if page_index > UINT64_MAX // page_size:
            mappings.append({
                "entry_index": entry_index,
                "status": "segment_relative_offset_overflow",
                "segment_index": segment_index,
                "page_index": page_index,
            })
            invalid_count += 1
            continue
        segment_relative_offset = page_index * page_size + page_offset
        if segment_relative_offset > UINT64_MAX - POINTER_SIZE:
            mappings.append({
                "entry_index": entry_index,
                "status": "segment_relative_offset_overflow",
                "segment_index": segment_index,
                "page_index": page_index,
            })
            invalid_count += 1
            continue

        segment = image.segments[segment_index]
        if segment_relative_offset + POINTER_SIZE > segment.file_size:
            mappings.append({
                "entry_index": entry_index,
                "status": "pointer_outside_segment_file_data",
                "segment_index": segment_index,
                "segment_relative_offset": segment_relative_offset,
            })
            invalid_count += 1
            continue
        if segment_relative_offset + POINTER_SIZE > segment.vm_size:
            mappings.append({
                "entry_index": entry_index,
                "status": "pointer_outside_segment_vm_range",
                "segment_index": segment_index,
                "segment_relative_offset": segment_relative_offset,
            })
            invalid_count += 1
            continue

        expected_file_offset = segment.file_offset + segment_relative_offset
        if expected_file_offset != file_offset:
            mappings.append({
                "entry_index": entry_index,
                "status": "file_offset_mismatch",
                "segment_index": segment_index,
                "expected_file_offset": expected_file_offset,
                "actual_file_offset": file_offset,
                "segment_relative_offset": segment_relative_offset,
            })
            invalid_count += 1
            continue

        if segment_offset > UINT64_MAX - segment_relative_offset:
            mappings.append({
                "entry_index": entry_index,
                "status": "image_relative_vm_offset_overflow",
                "segment_index": segment_index,
                "segment_relative_offset": segment_relative_offset,
            })
            invalid_count += 1
            continue
        image_relative_vm_offset = segment_offset + segment_relative_offset

        mappings.append({
            "entry_index": entry_index,
            "command_index": command_index,
            "segment_index": segment_index,
            "segment_name": segment.name,
            "page_index": page_index,
            "page_offset": page_offset,
            "file_offset": file_offset,
            "expected_file_offset": expected_file_offset,
            "segment_relative_offset": segment_relative_offset,
            "image_relative_vm_offset": image_relative_vm_offset,
            "status": "mapped_image_relative_metadata",
            "runtime_address_available": False,
        })
        mapped_count += 1

    return {
        "version": 1,
        "mode": "image_relative_metadata_only",
        "runtime_addresses_computed": False,
        "entry_count": len(entries),
        "mapped_count": mapped_count,
        "invalid_count": invalid_count,
        "mappings": mappings,
    }
