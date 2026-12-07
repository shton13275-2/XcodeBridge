"""Aggregate static chained-fixup analysis stages into one per-site report.

This is an orchestration/reporting layer only. It maps file-backed sites and
summarizes bind-addend and rebase-target metadata; it never applies fixups,
computes loaded addresses, authenticates pointers, writes memory, or executes
Mach-O code.
"""
from __future__ import annotations

from typing import Any

from xcodebridge.fixup_locations import map_chained_fixup_locations
from xcodebridge.fixup_targets import calculate_chained_rebase_targets
from xcodebridge.fixup_values import calculate_chained_bind_addends
from xcodebridge.macho import ThinImage


def analyze_chained_fixups(
    image: ThinImage,
    plan: dict[str, Any],
) -> dict[str, Any]:
    """Combine site mapping and static bind/rebase analysis by plan entry index.

    Each stage retains its own status and output so a failed stage cannot be
    mistaken for a successful fixup. Bind symbol resolution is reported
    separately from addend arithmetic: an addend can be calculated even when
    export metadata is unavailable.
    """
    if not isinstance(image, ThinImage):
        raise TypeError("image must be a parsed ThinImage")
    if not isinstance(plan, dict):
        raise TypeError("plan must be a chained fixup plan dictionary")
    plan_entries = plan.get("entries")
    if not isinstance(plan_entries, list):
        raise ValueError("plan entries must be a list")

    location_report = map_chained_fixup_locations(image, plan)
    bind_report = calculate_chained_bind_addends(plan)
    rebase_report = calculate_chained_rebase_targets(image, plan)

    def index_results(report: dict[str, Any]) -> dict[int, dict[str, Any]]:
        values = report.get("mappings", report.get("entries", []))
        indexed: dict[int, dict[str, Any]] = {}
        if isinstance(values, list):
            for value in values:
                if not isinstance(value, dict):
                    continue
                index = value.get("entry_index")
                if isinstance(index, int) and not isinstance(index, bool):
                    indexed[index] = value
        return indexed

    locations = index_results(location_report)
    bind_values = index_results(bind_report)
    rebase_values = index_results(rebase_report)

    results: list[dict[str, Any]] = []
    status_counts: dict[str, int] = {}
    ready_count = 0
    invalid_count = 0
    unsupported_count = 0
    unresolved_count = 0

    for entry_index, plan_entry in enumerate(plan_entries):
        if not isinstance(plan_entry, dict):
            result = {
                "entry_index": entry_index,
                "kind": None,
                "status": "entry_metadata_invalid",
                "plan_entry": plan_entry,
            }
            invalid_count += 1
        else:
            kind = plan_entry.get("kind")
            location = locations.get(entry_index, {
                "entry_index": entry_index,
                "status": "location_result_missing",
            })
            bind_value = bind_values.get(entry_index)
            rebase_value = rebase_values.get(entry_index)

            if location.get("status") != "mapped_image_relative_metadata":
                status = "location_" + str(location.get("status", "invalid"))
                invalid_count += 1
            elif kind == "bind":
                if bind_value is None:
                    status = "bind_addend_result_missing"
                    invalid_count += 1
                elif bind_value.get("status") == "unsupported_bind_pointer_format":
                    status = "unsupported_bind_pointer_format"
                    unsupported_count += 1
                elif bind_value.get("status") != "combined_addend_available":
                    status = "bind_" + str(bind_value.get("status", "invalid"))
                    invalid_count += 1
                elif plan_entry.get("symbol_metadata_available") is not True:
                    status = "symbol_metadata_unavailable"
                    unresolved_count += 1
                else:
                    status = "bind_metadata_ready"
                    ready_count += 1
            elif kind == "rebase":
                if rebase_value is None:
                    status = "rebase_target_result_missing"
                    invalid_count += 1
                elif rebase_value.get("status") == "unsupported_rebase_pointer_format":
                    status = "unsupported_rebase_pointer_format"
                    unsupported_count += 1
                elif rebase_value.get("status") not in {
                    "image_relative_target_metadata_available",
                    "shared_cache_target_metadata_available",
                }:
                    status = "rebase_" + str(rebase_value.get("status", "invalid"))
                    invalid_count += 1
                else:
                    status = "rebase_metadata_ready"
                    ready_count += 1
            else:
                status = "unsupported_pointer_kind"
                unsupported_count += 1

            result = {
                "entry_index": entry_index,
                "kind": kind,
                "status": status,
                "plan_status": plan_entry.get("status"),
                "plan_entry": dict(plan_entry),
                "location": dict(location),
            }
            if bind_value is not None:
                result["bind_addend"] = dict(bind_value)
            if rebase_value is not None:
                result["rebase_target"] = dict(rebase_value)

        status_counts[result["status"]] = status_counts.get(result["status"], 0) + 1
        results.append(result)

    return {
        "version": 1,
        "mode": "static_chained_fixup_analysis_only",
        "entry_count": len(plan_entries),
        "ready_count": ready_count,
        "invalid_count": invalid_count,
        "unsupported_count": unsupported_count,
        "unresolved_count": unresolved_count,
        "status_counts": status_counts,
        "entries": results,
        "runtime_addresses_computed": False,
        "aslr_slide_applied": False,
        "pointer_authentication_performed": False,
        "fixups_applied": False,
        "memory_modified": False,
    }
