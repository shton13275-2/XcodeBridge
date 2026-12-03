"""Read-only Mach-O dependency analysis for an explicitly supplied bundle."""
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
BUNDLE_KINDS = {
    "application_bundle", "framework_bundle", "xpc_service_bundle",
    "app_extension_bundle", "resource_bundle", "plugin_bundle",
    "kernel_extension_bundle", "xcframework_bundle", "test_bundle",
}


def _bundle_binary_relationships(
    inventory: dict[str, Any], dependency_report: dict[str, Any], root: Path
) -> list[dict[str, Any]]:
    """Report filesystem containment only; do not infer canonical executables."""
    bundles = [
        item for item in inventory["entries"] if item["kind"] in BUNDLE_KINDS
    ]
    contained: dict[str, dict[str, Any]] = {
        item["path"]: {
            "path": item["path"],
            "kind": item["kind"],
            "macho_files": [],
            "architecture_slices": [],
        }
        for item in bundles
    }
    for image in dependency_report["images"]:
        try:
            relative = Path(image["path"]).resolve().relative_to(root).as_posix()
        except (OSError, ValueError):
            continue
        for bundle_path, record in contained.items():
            if relative.startswith(bundle_path.rstrip("/") + "/"):
                record["macho_files"].append(relative)
                record["architecture_slices"].append({
                    "path": relative,
                    "cpu_type": image["cpu_type"],
                    "cpu_subtype": image["cpu_subtype"],
                    "slice_index": image["slice_index"],
                })
    result = []
    for record in contained.values():
        record["macho_files"] = sorted(set(record["macho_files"]))
        record["architecture_slices"].sort(
            key=lambda item: (item["path"], item["slice_index"])
        )
        record["contains_macho"] = bool(record["macho_files"])
        result.append(record)
    return sorted(result, key=lambda item: item["path"])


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
                "path": item["path"], "status": "size_limit_exceeded",
                "size_bytes": size, "max_file_size": max_file_size,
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
            "schema_version": 2, "analysis_mode": "static_metadata_only",
            "resolution_scope": "explicit_input_files_only",
            "files": [], "images": [], "dependencies": [], "dependency_cycles": [],
            "limitations": ["No discovered Mach-O files passed the configured safety limits."],
        }

    relationships = _bundle_binary_relationships(inventory, dependency_report, root)
    resolution_counts: dict[str, int] = {}
    for edge in dependency_report["dependencies"]:
        resolution_counts[edge["resolution"]] = resolution_counts.get(edge["resolution"], 0) + 1

    partial = (
        inventory["status"] != "complete" or bool(truncation_reasons) or bool(skipped)
        or any(record["status"] == "error" for record in dependency_report["files"])
    )
    return {
        "schema_version": 2,
        "analysis_mode": "read_only_bundle_static_dependency_analysis",
        "status": "partial" if partial else "complete",
        "bundle_inventory": inventory,
        "limits": {
            "max_entries": max_entries, "max_depth": max_depth,
            "max_macho_files": max_macho_files, "max_file_size": max_file_size,
        },
        "summary": {
            "macho_files_discovered": len(discovered),
            "macho_files_selected": len(selected),
            "macho_files_skipped": len(skipped),
            "images_parsed": len(dependency_report["images"]),
            "dependency_edges": len(dependency_report["dependencies"]),
            "resolution_counts": dict(sorted(resolution_counts.items())),
            "truncated_reasons": sorted(set(truncation_reasons)),
        },
        "bundle_binary_relationships": relationships,
        "skipped_files": skipped,
        "dependency_analysis": dependency_report,
        "limitations": [
            "Bundle relationships describe filesystem containment only; they do not identify canonical executable names.",
            "Framework Info.plist metadata and CFBundleExecutable are not interpreted.",
            "Only Mach-O files discovered by the bounded inventory are analyzed.",
            "No symlink is followed; candidate paths are rechecked before parsing.",
            "Files above configured size/count limits are skipped.",
            "Dependency resolution is limited to explicitly supplied bundle images.",
            "@rpath search order and @loader_path/@executable_path expansion are not implemented.",
            "System dependencies are classified by path prefix and are not verified on disk.",
            "No binary is loaded or executed; this is not a dyld implementation.",
            "A complete report does not mean every dependency is resolved or Xcode is runnable.",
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
            args.bundle, max_entries=args.max_entries, max_depth=args.max_depth,
            max_macho_files=args.max_macho_files, max_file_size=args.max_file_size,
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
