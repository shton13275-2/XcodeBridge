"""Read-only static dependency inventory for explicitly supplied Mach-O files.

This module never follows embedded paths, loads libraries, or executes binaries.
Resolution is limited to exact install-name matches among the input files.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path, PurePosixPath
from typing import Any

from xcodebridge.macho import MachOParseError, parse_file


SYSTEM_PREFIXES = ("/usr/lib/", "/System/Library/")


def _images_for(path: Path) -> list[dict[str, Any]]:
    parsed = parse_file(path)
    records = []
    for index, fat_slice in enumerate(parsed.slices):
        image = fat_slice.image
        install_names = [
            command.details.get("path")
            for command in image.commands
            if command.name == "LC_ID_DYLIB" and command.details.get("path")
        ]
        records.append({
            "id": f"{path}#slice{index}",
            "path": str(path),
            "slice_index": index,
            "cpu_type": image.cpu_type,
            "cpu_subtype": image.cpu_subtype,
            "file_type": image.file_type_name,
            "install_name": install_names[0] if install_names else None,
            "rpaths": list(image.rpaths),
            "dependencies": list(image.dylibs),
        })
    return records


def analyze_files(paths: list[str | Path]) -> dict[str, Any]:
    """Inventory dependencies for the explicitly supplied files only."""
    if not paths:
        raise ValueError("at least one Mach-O input file is required")

    files: list[dict[str, Any]] = []
    images: list[dict[str, Any]] = []
    for supplied in paths:
        path = Path(supplied).expanduser().resolve()
        try:
            records = _images_for(path)
        except (OSError, MachOParseError) as exc:
            files.append({"path": str(path), "status": "error", "error": str(exc)})
            continue
        files.append({"path": str(path), "status": "parsed", "slice_count": len(records)})
        images.extend(records)

    install_name_index: dict[str, list[dict[str, Any]]] = {}
    basename_index: dict[str, list[dict[str, Any]]] = {}
    for image in images:
        install_name = image["install_name"]
        if install_name:
            install_name_index.setdefault(install_name, []).append(image)
            basename_index.setdefault(PurePosixPath(install_name).name, []).append(image)

    edges: list[dict[str, Any]] = []
    for image in images:
        for dependency in image["dependencies"]:
            edge: dict[str, Any] = {
                "source": image["id"],
                "dependency": dependency,
                "target": None,
                "resolution": "unresolved",
                "note": "No matching explicitly supplied image was found.",
            }
            if dependency.startswith(SYSTEM_PREFIXES):
                edge.update(
                    resolution="system_dependency",
                    note="System path recorded only; the file was not accessed.",
                )
            else:
                candidates = install_name_index.get(dependency, [])
                match_kind = "exact_install_name"
                if not candidates and dependency.startswith("@rpath/"):
                    candidates = basename_index.get(PurePosixPath(dependency).name, [])
                    match_kind = "basename_candidate_only"

                if candidates:
                    compatible = [
                        candidate for candidate in candidates
                        if candidate["cpu_type"] == image["cpu_type"]
                        and candidate["cpu_subtype"] == image["cpu_subtype"]
                    ]
                    if len(compatible) == 1 and match_kind == "exact_install_name":
                        edge.update(
                            target=compatible[0]["id"],
                            resolution="resolved_exact",
                            note="Exact install-name and CPU type/subtype match within supplied inputs.",
                        )
                    elif len(compatible) > 1:
                        edge.update(
                            resolution="ambiguous",
                            note="Multiple supplied images match this dependency and architecture.",
                        )
                    elif candidates and not compatible:
                        edge.update(
                            resolution="architecture_mismatch",
                            note="A name match exists, but no supplied slice has the same CPU type/subtype.",
                        )
                    elif match_kind == "basename_candidate_only":
                        edge.update(
                            resolution="candidate_only",
                            note="Basename matches, but @rpath search order was not evaluated.",
                        )
            edges.append(edge)

    return {
        "schema_version": 1,
        "analysis_mode": "static_metadata_only",
        "resolution_scope": "explicit_input_files_only",
        "files": files,
        "images": images,
        "dependencies": edges,
        "limitations": [
            "Embedded dependency paths are never opened or followed.",
            "No library is loaded and no binary code is executed.",
            "Only exact LC_ID_DYLIB install-name matches are resolved.",
            "@rpath basename matches are candidates, not confirmed resolutions; rpath order is not evaluated.",
            "@loader_path and @executable_path are not expanded.",
            "System dependencies are classified by path prefix and are not verified on disk.",
            "This is not a dyld implementation and does not prove runtime loadability.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Inventory Mach-O dylib dependencies without loading or executing binaries."
    )
    parser.add_argument("binaries", nargs="+", type=Path, help="explicit Mach-O input files")
    parser.add_argument("--output", type=Path, help="write JSON report to this path")
    args = parser.parse_args()

    try:
        report = analyze_files(args.binaries)
    except ValueError as exc:
        parser.error(str(exc))
    rendered = json.dumps(report, ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(rendered + "\n", encoding="utf-8")
    else:
        print(rendered)
    return 1 if any(item["status"] == "error" for item in report["files"]) else 0


if __name__ == "__main__":
    raise SystemExit(main())
