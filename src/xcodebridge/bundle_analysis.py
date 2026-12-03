"""Read-only Mach-O dependency analysis for an explicitly supplied bundle.

This orchestrator reuses the bounded filesystem inventory and existing static
Mach-O dependency parser. It never follows bundle symlinks, loads libraries,
or executes binaries.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from xcodebridge.bundle_inventory import inventory_bundle
from xcodebridge.dependencies import analyze_files

DEFAULT_MAX_MACHO_FILES = 50_000
DEFAULT_MAX_FILE_SIZE = 512 * 1024 * 1024


def analyze_bundle(
    bundle_path: str | Path,
    *,
    max_entries: int = 250_000,
    max_depth: int = 64,
    max_macho_files: int = DEFAULT_MAX_MACHO_FILES,
    max_file_size: int = DEFAULT_MAX_FILE_SIZE,
) -> dict[str, Any]:
    """Inventory a bundle and statically analyze discovered Mach-O files."""
    if not isinstance(max_macho_files, int) or isinstance(max_macho_files, bool) or max_macho_files < 1:
        raise ValueError("max_macho_files must be a positive integer")
    if not isinstance(max_file_size, int) or isinstance(max_file_size, bool) or max_file_size < 1:
        raise ValueError("max_file_size must be a positive integer")

    inventory = inventory_bundle(bundle_path, max_entries=max_entries, max_depth=max_depth)
    root = Path(inventory["root"])
    discovered = [item for item in inventory["entries"] if item["kind"] == "macho_binary"]

    selected: list[Path] = []
    skipped: list[dict[str, Any]] = []
    truncation_reasons = list(inventory["summary"]["truncated_reasons"])

    for item in discovered:
        candidate = root / Path(item["path"])
        try:
            if candidate.is_symlink():
                skipped.append({"path": item["path"], "status": "symlink_skipped"})
                continue
            resolved = candidate.resolve(strict=True)
            resolved.relative_to(root)
            size = resolved.stat().st_size
        except (OSError, ValueError) as exc:
            skipped.append({
                "path": item["path"],
                "status": "unavailable_or_outside_bundle",
                "error": str(exc),
            })
            continue

        if size > max_file_size:
            skipped.append({
                "path": item["path"],
                "status": "size_limit_exceeded",
                "size_bytes": size,
                "max_file_size": max_file_size,
            })
            continue
        if len(selected) >= max_macho_files:
            truncation_reasons.append("max_macho_files_reached")
            break
        selected.append(resolved)

    if selected:
        dependency_report = analyze_files(selected)
    else:
        dependency_report = {
            "schema_version": 1,
            "analysis_mode": "static_metadata_only",
            "resolution_scope": "explicit_input_files_only",
            "files": [],
            "images": [],
            "dependencies": [],
            "dependency_cycles": [],
            "limitations": ["No discovered Mach-O files passed the configured safety limits."],
        }

    partial = (
        inventory["status"] != "complete"
        or bool(truncation_reasons)
        or bool(skipped)
        or any(record["status"] == "error" for record in dependency_report["files"])
    )
    return {
        "schema_version": 1,
        "analysis_mode": "read_only_bundle_static_dependency_analysis",
        "status": "partial" if partial else "complete",
        "bundle_inventory": inventory,
        "limits": {
            "max_entries": max_entries,
            "max_depth": max_depth,
            "max_macho_files": max_macho_files,
            "max_file_size": max_file_size,
        },
        "summary": {
            "macho_files_discovered": len(discovered),
            "macho_files_selected": len(selected),
            "macho_files_skipped": len(skipped),
            "images_parsed": len(dependency_report["images"]),
            "dependency_edges": len(dependency_report["dependencies"]),
            "unresolved_edges": sum(
                edge["resolution"] in {
                    "unresolved", "requires_dyld_context", "requires_rpath_expansion",
                    "candidate_only", "architecture_mismatch", "ambiguous",
                }
                for edge in dependency_report["dependencies"]
            ),
            "truncated_reasons": sorted(set(truncation_reasons)),
        },
        "skipped_files": skipped,
        "dependency_analysis": dependency_report,
        "limitations": [
            "Only Mach-O files discovered by the filesystem inventory are analyzed.",
            "No symlink is followed; candidate paths are rechecked before parsing.",
            "Files above configured size/count limits are skipped.",
            "Dependency resolution is limited to explicitly supplied bundle images.",
            "dyld run-path ordering and token expansion are not implemented.",
            "System dependencies are classified by path prefix and are not verified on disk.",
            "No binary is loaded or executed; this is not a dyld implementation.",
            "A complete report does not mean every dependency is resolved.",
            "A real Xcode.app scan is required to establish the actual Xcode dependency graph.",
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Inventory a bundle and statically inspect discovered Mach-O dependencies."
    )
    parser.add_argument("bundle", type=Path, help="explicit application bundle directory")
    parser.add_argument("--max-entries", type=int, default=250_000)
    parser.add_argument("--max-depth", type=int, default=64)
    parser.add_argument("--max-macho-files", type=int, default=DEFAULT_MAX_MACHO_FILES)
    parser.add_argument("--max-file-size", type=int, default=DEFAULT_MAX_FILE_SIZE)
    parser.add_argument("--output", type=Path, help="write JSON report to this path")
    args = parser.parse_args(argv)

    try:
        report = analyze_bundle(
            args.bundle,
            max_entries=args.max_entries,
            max_depth=args.max_depth,
            max_macho_files=args.max_macho_files,
            max_file_size=args.max_file_size,
        )
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    rendered = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    else:
        print(rendered, end="")
    return 1 if report["status"] == "partial" else 0


if __name__ == "__main__":
    raise SystemExit(main())
