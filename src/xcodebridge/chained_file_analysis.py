"""Read-only chained-fixup analysis for Mach-O files and explicit dependencies.

Only the root file and dependency files explicitly supplied by the caller are
opened. Embedded dependency paths are never searched or followed implicitly.
"""
from __future__ import annotations

import argparse
import json
import sys
from collections.abc import Mapping
from pathlib import Path
from typing import Any

from xcodebridge.fixup_analysis import analyze_chained_fixups
from xcodebridge.fixup_plan import build_chained_fixup_plan
from xcodebridge.macho import MachOFile, ThinImage, parse_file

DEFAULT_MAX_FILE_SIZE = 512 * 1024 * 1024
_SUMMARY_FIELDS = (
    "ready_count",
    "invalid_count",
    "unsupported_count",
    "unresolved_count",
)


def _normalize_dependency_paths(
    dependency_paths: Mapping[str, str | Path] | None,
) -> dict[str, Path]:
    if dependency_paths is None:
        return {}
    if not isinstance(dependency_paths, Mapping):
        raise TypeError("dependency_paths must map Mach-O install names to explicit file paths")

    normalized: dict[str, Path] = {}
    for install_name, file_path in dependency_paths.items():
        if not isinstance(install_name, str) or not install_name.strip():
            raise ValueError("dependency install names must be non-empty strings")
        if not isinstance(file_path, (str, Path)):
            raise TypeError("dependency file paths must be strings or pathlib.Path values")
        if isinstance(file_path, str) and not file_path.strip():
            raise ValueError("dependency file paths must be non-empty")
        normalized[install_name] = Path(file_path)
    return normalized


def _parse_dependency_inputs(
    dependency_paths: Mapping[str, Path],
    *,
    max_file_size: int,
) -> dict[str, dict[str, Any]]:
    """Parse only caller-supplied dependency files and preserve parse failures."""
    records: dict[str, dict[str, Any]] = {}
    for install_name, file_path in dependency_paths.items():
        try:
            parsed = parse_file(file_path, max_file_size=max_file_size)
        except (OSError, ValueError) as exc:
            records[install_name] = {
                "install_name": install_name,
                "path": str(file_path),
                "status": "dependency_file_parse_error",
                "error": str(exc),
                "parsed": None,
            }
        else:
            records[install_name] = {
                "install_name": install_name,
                "path": str(file_path),
                "status": "parsed",
                "format": parsed.format,
                "slice_count": len(parsed.slices),
                "parsed": parsed,
            }
    return records


def _select_dependency_slices(
    image: ThinImage,
    dependency_records: Mapping[str, dict[str, Any]],
) -> tuple[dict[str, ThinImage], list[dict[str, Any]]]:
    """Select the explicit dependency closure reachable from the root image.

    The closure follows only exact install-name strings found in load commands
    of the root image and already selected dependency images. It never expands
    paths or searches the filesystem.
    """
    selected: dict[str, ThinImage] = {}
    reports_by_name: dict[str, dict[str, Any]] = {}
    reachable: set[str] = set()
    pending = list(image.dylibs)
    cursor = 0

    while cursor < len(pending):
        install_name = pending[cursor]
        cursor += 1
        if install_name in reachable:
            continue
        reachable.add(install_name)

        record = dependency_records.get(install_name)
        if record is None:
            reports_by_name[install_name] = {
                "install_name": install_name,
                "path": None,
                "status": "dependency_file_not_supplied",
            }
            continue

        report: dict[str, Any] = {
            "install_name": install_name,
            "path": record["path"],
            "status": record["status"],
        }
        parsed = record.get("parsed")
        if not isinstance(parsed, MachOFile):
            if record.get("error") is not None:
                report["error"] = record["error"]
            reports_by_name[install_name] = report
            continue

        matches = [
            (slice_index, fat_slice.image)
            for slice_index, fat_slice in enumerate(parsed.slices)
            if (
                fat_slice.image.cpu_type == image.cpu_type
                and fat_slice.image.cpu_subtype == image.cpu_subtype
            )
        ]
        report["candidate_slice_count"] = len(matches)
        if not matches:
            report["status"] = "dependency_architecture_slice_not_found"
        elif len(matches) > 1:
            report["status"] = "dependency_architecture_slice_ambiguous"
            report["matching_slice_indices"] = [index for index, _ in matches]
        else:
            slice_index, dependency_image = matches[0]
            selected[install_name] = dependency_image
            report["status"] = "dependency_image_selected"
            report["selected_slice_index"] = slice_index
            # Follow only load-command install names from a selected image.
            pending.extend(dependency_image.dylibs)
        reports_by_name[install_name] = report

    for install_name in dependency_records:
        if install_name not in reachable:
            record = dependency_records[install_name]
            reports_by_name[install_name] = {
                "install_name": install_name,
                "path": record["path"],
                "status": "dependency_install_name_not_referenced",
            }

    reports = [reports_by_name[name] for name in reports_by_name]
    return selected, reports


def analyze_chained_fixup_file(
    path: str | Path,
    *,
    dependency_paths: Mapping[str, str | Path] | None = None,
    max_file_size: int = DEFAULT_MAX_FILE_SIZE,
) -> dict[str, Any]:
    """Analyze chained fixups from one Mach-O file and optional explicit dependencies.

    dependency_paths maps an exact dylib install name from the root image's
    load commands to a caller-supplied file path. A dependency is made available
    to symbol resolution only when exactly one slice matches the root image's
    CPU type and subtype. No install name is automatically searched on disk.
    """
    normalized_dependencies = _normalize_dependency_paths(dependency_paths)
    parsed = parse_file(path, max_file_size=max_file_size)
    dependency_records = _parse_dependency_inputs(
        normalized_dependencies,
        max_file_size=max_file_size,
    )

    slice_reports: list[dict[str, Any]] = []
    aggregate = {field: 0 for field in _SUMMARY_FIELDS}
    status_counts: dict[str, int] = {}
    chained_command_count = 0
    entry_count = 0
    selected_dependency_total = 0

    for slice_index, fat_slice in enumerate(parsed.slices):
        image = fat_slice.image
        dependency_images, dependency_selection = _select_dependency_slices(
            image,
            dependency_records,
        )
        plan = build_chained_fixup_plan(
            image,
            dependency_images=dependency_images,
        )
        analysis = analyze_chained_fixups(image, plan)

        chained_command_count += plan["command_count"]
        entry_count += plan["entry_count"]
        selected_dependency_total += len(dependency_images)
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
            "dependency_images_supplied": len(dependency_images),
            "dependency_selection": dependency_selection,
            "plan_summary": {
                "segment_count": plan["segment_count"],
                "entry_count": plan["entry_count"],
                "bind_count": plan["bind_count"],
                "rebase_count": plan["rebase_count"],
                "unsupported_count": plan["unsupported_count"],
            },
            "analysis": analysis,
        })

    dependency_input_reports = [
        {
            key: value
            for key, value in record.items()
            if key != "parsed"
        }
        for record in dependency_records.values()
    ]

    return {
        "version": 2,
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
            "dependency_files_supplied": len(normalized_dependencies),
            "dependency_images_selected_across_slices": selected_dependency_total,
            **aggregate,
            "status_counts": dict(sorted(status_counts.items())),
        },
        "dependency_inputs": dependency_input_reports,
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
        "limitations": [
            "Only the root file and dependency files explicitly supplied by the caller are opened.",
            "Embedded dependency paths are never searched or followed implicitly.",
            "Explicit dependencies are followed only through exact install names in the root image and selected dependency load commands.",
            "A dependency image is selected only when exactly one slice matches CPU type and subtype.",
            "Dependencies not supplied by the caller remain unresolved, including transitive re-export providers.",
            "Unprovided, unreadable, architecture-mismatched, or ambiguous dependencies remain unresolved.",
            "Static export metadata resolution does not calculate live symbol addresses or apply pointer fixups.",
            "A successful static report does not establish dyld, Objective-C, Swift, AppKit, or Xcode runtime compatibility.",
            "Synthetic fixture success is not validation against an authentic Xcode.app binary.",
        ],
    }


def _parse_dependency_argument(value: str) -> tuple[str, str]:
    install_name, separator, file_path = value.partition("=")
    if not separator or not install_name.strip() or not file_path.strip():
        raise argparse.ArgumentTypeError(
            "dependency must use INSTALL_NAME=FILE_PATH"
        )
    return install_name, file_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Read-only chained-fixup analysis for a Mach-O file."
    )
    parser.add_argument("path", type=Path, help="Mach-O or FAT Mach-O file")
    parser.add_argument(
        "--dependency",
        action="append",
        default=[],
        type=_parse_dependency_argument,
        metavar="INSTALL_NAME=FILE_PATH",
        help="explicit dependency image; may be supplied more than once",
    )
    parser.add_argument(
        "--max-file-size",
        type=int,
        default=DEFAULT_MAX_FILE_SIZE,
        help="maximum input size in bytes (default: 512 MiB)",
    )
    parser.add_argument("--output", type=Path, help="write the JSON report to this path")
    args = parser.parse_args(argv)

    dependency_paths: dict[str, str] = {}
    for install_name, file_path in args.dependency:
        if install_name in dependency_paths:
            parser.error(f"duplicate dependency install name: {install_name}")
        dependency_paths[install_name] = file_path

    try:
        report = analyze_chained_fixup_file(
            args.path,
            dependency_paths=dependency_paths,
            max_file_size=args.max_file_size,
        )
        rendered = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
        if args.output:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(rendered, encoding="utf-8")
        else:
            print(rendered, end="")
    except (OSError, TypeError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
