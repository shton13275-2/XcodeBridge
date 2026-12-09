"""Read-only Mach-O dependency and optional chained-fixup analysis for a bundle."""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any, Sequence

from xcodebridge.bundle_chained_analysis import analyze_bundle_chained_roots
from xcodebridge.bundle_inventory import inventory_bundle
from xcodebridge.dependencies import analyze_files

DEFAULT_MAX_MACHO_FILES = 50_000
DEFAULT_MAX_FILE_SIZE = 512 * 1024 * 1024
DEFAULT_MAX_CHAINED_ROOTS = 128
BUNDLE_KINDS = {
    "application_bundle", "framework_bundle", "xpc_service_bundle",
    "app_extension_bundle", "resource_bundle", "plugin_bundle",
    "kernel_extension_bundle", "xcframework_bundle", "test_bundle",
}


def _bundle_binary_relationships(
    inventory: dict[str, Any], dependency_report: dict[str, Any], root: Path
) -> list[dict[str, Any]]:
    """Report filesystem containment only; do not infer canonical executables."""
    bundles = [item for item in inventory["entries"] if item["kind"] in BUNDLE_KINDS]
    contained = {
        item["path"]: {
            "path": item["path"], "kind": item["kind"],
            "macho_files": [], "architecture_slices": [],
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
                    "path": relative, "cpu_type": image["cpu_type"],
                    "cpu_subtype": image["cpu_subtype"], "slice_index": image["slice_index"],
                })
    result = []
    for record in contained.values():
        record["macho_files"] = sorted(set(record["macho_files"]))
        record["architecture_slices"].sort(key=lambda item: (item["path"], item["slice_index"]))
        record["contains_macho"] = bool(record["macho_files"])
        result.append(record)
    return sorted(result, key=lambda item: item["path"])



def _framework_dependency_inventory(
    inventory: dict[str, Any], dependency_report: dict[str, Any], root: Path
) -> dict[str, Any]:
    """Group statically observed Mach-O dependency edges by framework identity."""
    framework_entries = [
        item for item in inventory["entries"] if item["kind"] == "framework_bundle"
    ]
    framework_by_path: dict[str, dict[str, Any]] = {}
    framework_by_name: dict[str, list[str]] = {}
    for item in framework_entries:
        path = item["path"]
        name = Path(path).name[:-len(".framework")]
        framework_by_path[path] = {
            "path": path, "name": name, "macho_images": [],
            "incoming_references": [], "outgoing_references": [],
        }
        framework_by_name.setdefault(name, []).append(path)

    image_paths: dict[str, str] = {}
    image_frameworks: dict[str, str | None] = {}
    for image in dependency_report["images"]:
        try:
            relative = Path(image["path"]).resolve().relative_to(root).as_posix()
        except (OSError, ValueError, KeyError):
            continue
        image_id = image["id"]
        image_paths[image_id] = relative
        owners = [
            path for path in framework_by_path
            if relative.startswith(path.rstrip("/") + "/")
        ]
        owner = max(owners, key=len) if owners else None
        image_frameworks[image_id] = owner
        if owner is not None:
            framework_by_path[owner]["macho_images"].append({
                "id": image_id, "path": relative,
                "cpu_type": image["cpu_type"],
                "cpu_subtype": image["cpu_subtype"],
                "slice_index": image["slice_index"],
            })

    references: list[dict[str, Any]] = []
    for edge in dependency_report["dependencies"]:
        source_id = edge["source"]
        target_id = edge.get("target")
        source_path = image_paths.get(source_id)
        target_path = image_paths.get(target_id) if target_id else None
        source_framework = image_frameworks.get(source_id)
        target_framework = image_frameworks.get(target_id) if target_id else None
        dependency = edge["dependency"]
        components = dependency.replace("\\", "/").split("/")
        framework_components = [
            component for component in components if component.endswith(".framework")
        ]
        framework_name = (
            framework_components[-1][:-len(".framework")]
            if framework_components else None
        )
        if framework_name is None and target_framework is not None:
            framework_name = framework_by_path[target_framework]["name"]
        if framework_name is None:
            continue

        if target_framework is not None:
            scope = "bundle_framework"
        elif dependency.startswith("/System/Library/Frameworks/"):
            scope = "system_framework"
        elif dependency.startswith("/System/Library/PrivateFrameworks/"):
            scope = "system_private_framework"
        elif framework_name in framework_by_name:
            scope = "bundle_framework_unresolved"
        else:
            scope = "external_framework"

        references.append({
            "source_image": source_path,
            "source_framework": source_framework,
            "dependency": dependency,
            "framework_name": framework_name,
            "scope": scope,
            "resolution": edge["resolution"],
            "target_image": target_path,
            "target_framework": target_framework,
        })
        if source_framework is not None:
            framework_by_path[source_framework]["outgoing_references"].append(dependency)
        if target_framework is not None:
            framework_by_path[target_framework]["incoming_references"].append(source_path)

    frameworks = []
    for path, record in sorted(framework_by_path.items()):
        record["macho_images"].sort(key=lambda item: (item["path"], item["slice_index"]))
        record["incoming_references"] = sorted(record["incoming_references"])
        record["outgoing_references"] = sorted(record["outgoing_references"])
        record["referenced_by_non_framework_image"] = any(
            item["target_framework"] == path and item["source_framework"] is None
            for item in references
        )
        frameworks.append(record)

    scope_counts: dict[str, int] = {}
    resolution_counts: dict[str, int] = {}
    for reference in references:
        scope = reference["scope"]
        resolution = reference["resolution"]
        scope_counts[scope] = scope_counts.get(scope, 0) + 1
        resolution_counts[resolution] = resolution_counts.get(resolution, 0) + 1

    return {
        "schema_version": 1,
        "analysis_mode": "read_only_framework_dependency_correlation",
        "frameworks": frameworks,
        "references": references,
        "summary": {
            "framework_bundles": len(frameworks),
            "framework_references": len(references),
            "references_by_scope": dict(sorted(scope_counts.items())),
            "references_by_resolution": dict(sorted(resolution_counts.items())),
        },
        "limitations": [
            "Framework identity is derived from .framework path components and existing Mach-O dependency strings.",
            "CFBundleIdentifier, CFBundleExecutable, framework versions, symlinked Current links, and Info.plist metadata are not interpreted.",
            "Only dependency edges emitted by the existing static bundle analyzer are correlated; unresolved dyld tokens remain unresolved.",
            "System framework references are classified by install-name prefix and are not verified against an Apple SDK or host filesystem.",
            "No framework is loaded or executed, and this inventory does not establish API, ABI, behavior, or Xcode compatibility.",
        ],
    }

def _evidence_assessment(
    inventory: dict[str, Any],
    discovered_count: int,
    selected_count: int,
    skipped: list[dict[str, Any]],
    dependency_report: dict[str, Any],
    truncation_reasons: list[str],
) -> dict[str, Any]:
    files = dependency_report["files"]
    parse_errors = sum(item["status"] == "error" for item in files)
    parsed_files = sum(item["status"] == "parsed" for item in files)
    all_macho_parsed = (
        discovered_count > 0
        and selected_count == discovered_count
        and not skipped
        and parse_errors == 0
        and parsed_files == selected_count
        and not truncation_reasons
    )
    resolutions: dict[str, int] = {}
    for edge in dependency_report["dependencies"]:
        name = edge["resolution"]
        resolutions[name] = resolutions.get(name, 0) + 1
    non_system_edges = [
        edge for edge in dependency_report["dependencies"]
        if edge["resolution"] != "system_dependency"
    ]
    return {
        "filesystem_inventory_complete": inventory["status"] == "complete",
        "macho_coverage": (
            "no_macho_files_found" if discovered_count == 0
            else "all_discovered_files_parsed" if all_macho_parsed
            else "partial_or_failed"
        ),
        "all_discovered_macho_files_parsed": all_macho_parsed,
        "macho_parse_errors": parse_errors,
        "dependency_resolution_counts": dict(sorted(resolutions.items())),
        "all_non_system_dependencies_exactly_resolved": all(
            edge["resolution"] == "resolved_exact" for edge in non_system_edges
        ),
        "has_unresolved_or_context_dependent_dependencies": any(
            edge["resolution"] not in {"resolved_exact", "system_dependency"}
            for edge in dependency_report["dependencies"]
        ),
        "system_dependencies_unverified": resolutions.get("system_dependency", 0),
        "xcode_runtime_compatibility_established": False,
        "xcode_launch_established": False,
        "next_required_evidence": [
            "Scan an actual Xcode.app installation and retain its inventory report.",
            "Review every unresolved, ambiguous, candidate-only, and context-dependent dependency.",
            "Validate required system frameworks and services in a separate, controlled compatibility study.",
            "Treat process creation, loader success, framework initialization, and usable GUI startup as separate XB7 milestones.",
        ],
    }


def analyze_bundle(
    bundle_path: str | Path,
    *,
    max_entries: int = 250_000,
    max_depth: int = 64,
    max_macho_files: int = DEFAULT_MAX_MACHO_FILES,
    max_file_size: int = DEFAULT_MAX_FILE_SIZE,
    chained_roots: Sequence[str | Path] | None = None,
    max_chained_roots: int = DEFAULT_MAX_CHAINED_ROOTS,
) -> dict[str, Any]:
    """Inventory a bundle and statically analyze its discovered Mach-O files.

    When chained_roots is provided, each explicitly selected bundle-relative
    or absolute Mach-O path also receives chained-fixup analysis. Dependency
    paths for that analysis are derived only from confirmed edges in this
    bundle's explicit static dependency graph.
    """
    if not isinstance(max_macho_files, int) or isinstance(max_macho_files, bool) or max_macho_files < 1:
        raise ValueError("max_macho_files must be a positive integer")
    if not isinstance(max_file_size, int) or isinstance(max_file_size, bool) or max_file_size < 1:
        raise ValueError("max_file_size must be a positive integer")
    if not isinstance(max_chained_roots, int) or isinstance(max_chained_roots, bool) or max_chained_roots < 1:
        raise ValueError("max_chained_roots must be a positive integer")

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
                "path": item["path"], "status": "unavailable_or_outside_bundle",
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

    chained_analysis = None
    if chained_roots is not None:
        chained_analysis = analyze_bundle_chained_roots(
            root,
            chained_roots,
            dependency_report,
            selected,
            max_file_size=max_file_size,
            max_roots=max_chained_roots,
        )

    relationships = _bundle_binary_relationships(inventory, dependency_report, root)
    framework_inventory = _framework_dependency_inventory(inventory, dependency_report, root)
    resolution_counts: dict[str, int] = {}
    for edge in dependency_report["dependencies"]:
        resolution_counts[edge["resolution"]] = resolution_counts.get(edge["resolution"], 0) + 1
    partial = (
        inventory["status"] != "complete" or bool(truncation_reasons) or bool(skipped)
        or any(record["status"] == "error" for record in dependency_report["files"])
        or (chained_analysis is not None and chained_analysis["status"] != "complete")
    )
    evidence = _evidence_assessment(
        inventory, len(discovered), len(selected), skipped, dependency_report, truncation_reasons
    )
    if chained_analysis is not None:
        evidence["chained_fixup_analysis_status"] = chained_analysis["status"]

    report = {
        "schema_version": 3,
        "analysis_mode": "read_only_bundle_static_dependency_analysis",
        "status": "partial" if partial else "complete",
        "bundle_inventory": inventory,
        "limits": {
            "max_entries": max_entries, "max_depth": max_depth,
            "max_macho_files": max_macho_files, "max_file_size": max_file_size,
            "max_chained_roots": max_chained_roots,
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
        "evidence_assessment": evidence,
        "bundle_binary_relationships": relationships,
        "framework_dependency_inventory": framework_inventory,
        "skipped_files": skipped,
        "dependency_analysis": dependency_report,
        "limitations": [
            "Bundle relationships describe filesystem containment only; they do not identify canonical executable names.",
            "Framework Info.plist metadata and CFBundleExecutable are not interpreted.",
            "Framework dependency correlation is path/install-name based and does not prove that a framework binary is the canonical bundle executable.",
            "Only Mach-O files discovered by the bounded inventory are analyzed.",
            "No symlink is followed; candidate paths are rechecked before parsing.",
            "Files above configured size/count limits are skipped.",
            "Dependency resolution is limited to explicitly supplied bundle images.",
            "Only lexical @loader_path expansion and ordered @rpath evaluation rooted at @loader_path are supported; @executable_path, absolute runpath roots, and dyld fallback locations remain context-dependent.",
            "System dependencies are classified by path prefix and are not verified on disk.",
            "No binary is loaded or executed; this is not a dyld implementation.",
            "A complete report does not mean every dependency is resolved or Xcode is runnable.",
            "A real Xcode.app scan is required to establish the actual Xcode dependency graph.",
        ],
    }
    if chained_analysis is not None:
        report["chained_fixup_analysis"] = chained_analysis
        report["limitations"].append(
            "Opt-in chained-fixup analysis uses only the explicitly selected roots and dependency files confirmed by this bundle graph."
        )
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Inventory a bundle and statically inspect discovered Mach-O dependencies."
    )
    parser.add_argument("bundle", type=Path, help="explicit application bundle directory")
    parser.add_argument("--max-entries", type=int, default=250_000)
    parser.add_argument("--max-depth", type=int, default=64)
    parser.add_argument("--max-macho-files", type=int, default=DEFAULT_MAX_MACHO_FILES)
    parser.add_argument("--max-file-size", type=int, default=DEFAULT_MAX_FILE_SIZE)
    parser.add_argument(
        "--chained-root",
        action="append",
        default=None,
        metavar="BUNDLE_RELATIVE_PATH",
        help="also analyze chained fixups for this explicitly selected Mach-O file; may be supplied more than once",
    )
    parser.add_argument("--max-chained-roots", type=int, default=DEFAULT_MAX_CHAINED_ROOTS)
    parser.add_argument("--output", type=Path, help="write JSON report to this path")
    args = parser.parse_args(argv)
    try:
        report = analyze_bundle(
            args.bundle, max_entries=args.max_entries, max_depth=args.max_depth,
            max_macho_files=args.max_macho_files, max_file_size=args.max_file_size,
            chained_roots=args.chained_root, max_chained_roots=args.max_chained_roots,
        )
    except (OSError, TypeError, ValueError) as exc:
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
