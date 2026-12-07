"""Read-only integration of bundle dependency graphs with chained-fixup analysis.

Only Mach-O files already selected from the explicitly scanned bundle are used
as dependency inputs. The caller must explicitly name each chained-fixup root;
this module never guesses a bundle's canonical executable.
"""
from __future__ import annotations

from collections import deque
from pathlib import Path
from typing import Any, Sequence

from xcodebridge.chained_file_analysis import analyze_chained_fixup_file

_RESOLVED_EDGE_STATUSES = frozenset({
    "resolved_exact",
    "resolved_loader_path",
    "resolved_rpath",
})
_FIXUP_SUMMARY_FIELDS = (
    "ready_count",
    "invalid_count",
    "unsupported_count",
    "unresolved_count",
)


def _normalize_roots(
    bundle_root: Path,
    root_paths: Sequence[str | Path],
    selected_paths: Sequence[Path],
    *,
    max_roots: int,
) -> list[tuple[Path, str]]:
    if isinstance(root_paths, (str, bytes, Path)) or not isinstance(root_paths, Sequence):
        raise TypeError("chained_roots must be a sequence of bundle-relative or absolute paths")
    if not root_paths:
        raise ValueError("chained_roots must contain at least one Mach-O path")
    if len(root_paths) > max_roots:
        raise ValueError(f"chained_roots exceeds configured limit ({max_roots})")

    selected = {path.resolve() for path in selected_paths}
    normalized: list[tuple[Path, str]] = []
    seen: set[Path] = set()
    for supplied in root_paths:
        if not isinstance(supplied, (str, Path)):
            raise TypeError("each chained root must be a string or pathlib.Path")
        if isinstance(supplied, str) and not supplied.strip():
            raise ValueError("chained root paths must be non-empty")
        candidate = Path(supplied).expanduser()
        candidate = candidate if candidate.is_absolute() else bundle_root / candidate
        if candidate.is_symlink():
            raise ValueError(f"chained root must not be a symbolic link: {supplied}")
        try:
            resolved = candidate.resolve(strict=True)
            relative = resolved.relative_to(bundle_root).as_posix()
        except (OSError, ValueError) as exc:
            raise ValueError(f"chained root must be an existing path inside the bundle: {supplied}") from exc
        if resolved not in selected:
            raise ValueError(
                f"chained root is not a selected Mach-O file in the bundle: {relative}"
            )
        if resolved in seen:
            raise ValueError(f"duplicate chained root: {relative}")
        seen.add(resolved)
        normalized.append((resolved, relative))
    return normalized


def _dependency_closure_for_root(
    root_images: Sequence[dict[str, Any]],
    dependency_report: dict[str, Any],
) -> tuple[dict[str, str], list[dict[str, Any]], list[dict[str, Any]], list[dict[str, Any]]]:
    """Build a conservative install-name map from confirmed graph edges.

    A name is mapped only when every reachable occurrence has a confirmed edge
    and all confirmed occurrences identify the same file. This avoids silently
    flattening context-dependent or per-architecture differences into one
    install-name-to-path mapping.
    """
    images_by_id = {image["id"]: image for image in dependency_report["images"]}
    edges_by_source: dict[str, list[dict[str, Any]]] = {}
    for edge in dependency_report["dependencies"]:
        edges_by_source.setdefault(edge["source"], []).append(edge)

    pending = deque(image["id"] for image in root_images)
    visited: set[str] = set()
    paths_by_name: dict[str, set[str]] = {}
    gaps_by_name: dict[str, list[dict[str, Any]]] = {}
    graph_gaps: list[dict[str, Any]] = []

    while pending:
        source_id = pending.popleft()
        if source_id in visited:
            continue
        visited.add(source_id)
        for edge in edges_by_source.get(source_id, []):
            dependency = edge["dependency"]
            target_id = edge.get("target")
            if edge.get("resolution") not in _RESOLVED_EDGE_STATUSES or target_id not in images_by_id:
                gap = {
                    "source": source_id,
                    "dependency": dependency,
                    "resolution": edge.get("resolution", "unresolved"),
                    "note": edge.get("note"),
                }
                graph_gaps.append(gap)
                gaps_by_name.setdefault(dependency, []).append(gap)
                continue

            target = images_by_id[target_id]
            target_path = str(Path(target["path"]).resolve())
            paths_by_name.setdefault(dependency, set()).add(target_path)
            pending.append(target_id)

    dependency_paths: dict[str, str] = {}
    mapping_report: list[dict[str, Any]] = []
    conflicts: list[dict[str, Any]] = []
    all_names = sorted(set(paths_by_name) | set(gaps_by_name))
    for install_name in all_names:
        candidates = sorted(paths_by_name.get(install_name, set()))
        gaps = gaps_by_name.get(install_name, [])
        if gaps:
            mapping_report.append({
                "install_name": install_name,
                "status": "dependency_graph_edge_not_resolved",
                "candidate_paths": candidates,
                "graph_resolutions": sorted({item["resolution"] for item in gaps}),
            })
        elif len(candidates) > 1:
            conflict = {
                "install_name": install_name,
                "status": "dependency_graph_path_ambiguous",
                "candidate_paths": candidates,
            }
            conflicts.append(conflict)
            mapping_report.append(conflict.copy())
        elif len(candidates) == 1:
            dependency_paths[install_name] = candidates[0]
            mapping_report.append({
                "install_name": install_name,
                "path": candidates[0],
                "status": "mapped_from_resolved_bundle_edge",
            })

    return dependency_paths, mapping_report, graph_gaps, conflicts


def analyze_bundle_chained_roots(
    bundle_root: str | Path,
    root_paths: Sequence[str | Path],
    dependency_report: dict[str, Any],
    selected_paths: Sequence[Path],
    *,
    max_file_size: int,
    max_roots: int = 128,
) -> dict[str, Any]:
    """Analyze chained fixups for explicitly selected bundle Mach-O roots."""
    if not isinstance(max_roots, int) or isinstance(max_roots, bool) or max_roots < 1:
        raise ValueError("max_chained_roots must be a positive integer")
    root = Path(bundle_root).resolve()
    roots = _normalize_roots(root, root_paths, selected_paths, max_roots=max_roots)

    images_by_path: dict[Path, list[dict[str, Any]]] = {}
    for image in dependency_report["images"]:
        images_by_path.setdefault(Path(image["path"]).resolve(), []).append(image)
    file_errors = {
        Path(item["path"]).resolve(): item
        for item in dependency_report["files"]
        if item.get("status") == "error"
    }

    root_reports: list[dict[str, Any]] = []
    totals = {field: 0 for field in _FIXUP_SUMMARY_FIELDS}
    totals.update({
        "roots_requested": len(roots),
        "roots_analyzed": 0,
        "dependency_files_mapped": 0,
        "dependency_graph_gaps": 0,
        "dependency_mapping_conflicts": 0,
        "fixup_entries": 0,
    })

    for root_path, relative_path in roots:
        root_images = images_by_path.get(root_path, [])
        if not root_images:
            file_error = file_errors.get(root_path)
            root_reports.append({
                "root_path": relative_path,
                "status": "root_parse_error",
                "error": (
                    file_error.get("error") if file_error
                    else "No parsed Mach-O image was recorded for this selected file."
                ),
            })
            continue

        dependency_paths, mapping_report, graph_gaps, conflicts = (
            _dependency_closure_for_root(root_images, dependency_report)
        )
        analysis = analyze_chained_fixup_file(
            root_path,
            dependency_paths=dependency_paths,
            max_file_size=max_file_size,
        )
        selection_statuses = [
            item["status"]
            for slice_report in analysis["slices"]
            for item in slice_report["dependency_selection"]
        ]
        complete = (
            not graph_gaps
            and not conflicts
            and all(status == "dependency_image_selected" for status in selection_statuses)
        )
        status = "complete" if complete else "partial"
        summary = analysis["summary"]
        for field in _FIXUP_SUMMARY_FIELDS:
            totals[field] += summary[field]
        totals["roots_analyzed"] += 1
        totals["dependency_files_mapped"] += len(dependency_paths)
        totals["dependency_graph_gaps"] += len(graph_gaps)
        totals["dependency_mapping_conflicts"] += len(conflicts)
        totals["fixup_entries"] += summary["fixup_entries"]

        root_reports.append({
            "root_path": relative_path,
            "status": status,
            "dependency_paths": mapping_report,
            "dependency_graph_gaps": graph_gaps,
            "dependency_mapping_conflicts": conflicts,
            "analysis": analysis,
        })

    overall_status = (
        "complete"
        if totals["roots_analyzed"] == totals["roots_requested"]
        and all(item["status"] == "complete" for item in root_reports)
        else "partial"
    )
    return {
        "schema_version": 1,
        "analysis_mode": "read_only_bundle_chained_fixup_analysis",
        "status": overall_status,
        "summary": totals,
        "roots": root_reports,
        "limitations": [
            "Chained-fixup roots must be explicitly selected; bundle metadata is not used to guess canonical executables.",
            "Only files already discovered and selected by the bounded bundle scan can be used as dependency inputs.",
            "A dependency install name is mapped only when every reachable occurrence is resolved and identifies the same file.",
            "Context-dependent, ambiguous, architecture-dependent, and unresolved dependency edges remain unavailable.",
            "System dependencies are not opened or verified by this analysis.",
            "The analysis resolves static export metadata only; it does not calculate runtime addresses or apply fixups.",
            "No Mach-O image is loaded and no binary code is executed.",
            "Synthetic fixtures do not establish compatibility with an authentic Xcode.app installation.",
        ],
    }
