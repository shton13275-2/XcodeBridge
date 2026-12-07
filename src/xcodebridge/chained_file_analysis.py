"""Read-only end-to-end chained-fixup analysis for Mach-O files.

The input file is parsed from disk, then every architecture slice is passed
through the existing fixup planner and static analysis stages. No dependency
paths are followed, no image is loaded, and no pointer fixups are applied.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from xcodebridge.fixup_analysis import analyze_chained_fixups
from xcodebridge.fixup_plan import build_chained_fixup_plan
from xcodebridge.macho import parse_file

DEFAULT_MAX_FILE_SIZE = 512 * 1024 * 1024
_SUMMARY_FIELDS = (
    "ready_count",
    "invalid_count",
    "unsupported_count",
    "unresolved_count",
)


def analyze_chained_fixup_file(
    path: str | Path,
    *,
    max_file_size: int = DEFAULT_MAX_FILE_SIZE,
) -> dict[str, Any]:
    """Parse a Mach-O file and analyze chained fixups in every architecture slice.

    The file is opened only through the bounded, read-only Mach-O parser.
    Dependency images are deliberately not discovered or opened; self-export
    metadata is still available to the existing planner.
    """
    parsed = parse_file(path, max_file_size=max_file_size)
    slice_reports: list[dict[str, Any]] = []
    aggregate = {field: 0 for field in _SUMMARY_FIELDS}
    status_counts: dict[str, int] = {}
    chained_command_count = 0
    entry_count = 0

    for slice_index, fat_slice in enumerate(parsed.slices):
        image = fat_slice.image
        plan = build_chained_fixup_plan(image)
        analysis = analyze_chained_fixups(image, plan)

        chained_command_count += plan["command_count"]
        entry_count += plan["entry_count"]
        for field in _SUMMARY_FIELDS:
            aggregate[field] += analysis[field]
        for status, count in analysis["status_counts"].items():
            status_counts[status] = status_counts.get(status, 0) + count

        slice_reports.append({
            "slice_index": slice_index,
            "architecture": {
                "cpu_type": image.cpu_type,
                "cpu_subtype": image.cpu_subtype,
            },
            "file_type": image.file_type_name,
            "chained_fixup_command_count": plan["command_count"],
            "plan_summary": {
                "segment_count": plan["segment_count"],
                "entry_count": plan["entry_count"],
                "bind_count": plan["bind_count"],
                "rebase_count": plan["rebase_count"],
                "unsupported_count": plan["unsupported_count"],
            },
            "analysis": analysis,
        })

    return {
        "version": 1,
        "mode": "read_only_file_chained_fixup_analysis",
        "source": {
            "path": str(Path(path)),
            "format": parsed.format,
            "slice_count": len(parsed.slices),
        },
        "summary": {
            "architecture_slices": len(parsed.slices),
            "chained_fixup_commands": chained_command_count,
            "fixup_entries": entry_count,
            **aggregate,
            "status_counts": dict(sorted(status_counts.items())),
        },
        "slices": slice_reports,
        "execution_boundary": {
            "macho_code_executed": False,
            "image_loaded": False,
            "runtime_addresses_computed": False,
            "aslr_slide_applied": False,
            "pointer_authentication_performed": False,
            "fixups_applied": False,
            "memory_modified": False,
        },
        "dependency_images_supplied": 0,
        "limitations": [
            "Only the explicitly supplied Mach-O file is opened.",
            "Embedded dependency paths are not followed and dependency files are not opened.",
            "External imports may remain unresolved without explicitly supplied dependency images.",
            "A successful static report does not establish dyld, Objective-C, Swift, AppKit, or Xcode runtime compatibility.",
            "Synthetic fixture success is not validation against an authentic Xcode.app binary.",
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Read-only chained-fixup analysis for a Mach-O file."
    )
    parser.add_argument("path", type=Path, help="Mach-O or FAT Mach-O file")
    parser.add_argument(
        "--max-file-size",
        type=int,
        default=DEFAULT_MAX_FILE_SIZE,
        help="maximum input size in bytes (default: 512 MiB)",
    )
    parser.add_argument("--output", type=Path, help="write the JSON report to this path")
    args = parser.parse_args(argv)

    try:
        report = analyze_chained_fixup_file(
            args.path,
            max_file_size=args.max_file_size,
        )
        rendered = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
        if args.output:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(rendered, encoding="utf-8")
        else:
            print(rendered, end="")
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
