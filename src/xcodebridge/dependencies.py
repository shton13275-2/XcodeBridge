"""Read-only static dependency inventory for explicitly supplied Mach-O files.

This module never follows embedded paths, loads libraries, or executes binaries.
Resolution is limited to exact install-name matches among the input files.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path, PurePosixPath
import os
from typing import Any

from xcodebridge.macho import MachOParseError, parse_file

SYSTEM_PREFIXES = ("/usr/lib/", "/System/Library/")
DYLD_CONTEXT_PREFIXES = ("@loader_path/", "@executable_path/")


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


def _find_dependency_cycles(
    images: list[dict[str, Any]], edges: list[dict[str, Any]]
) -> list[dict[str, list[str]]]:
    """Find cycles among confirmed exact-match edges without loading files."""
    nodes = [image["id"] for image in images]
    adjacency = {node: [] for node in nodes}
    reverse = {node: [] for node in nodes}
    for edge in edges:
        source, target = edge["source"], edge["target"]
        if edge["resolution"] in {"resolved_exact", "resolved_loader_path", "resolved_rpath"} and target in adjacency:
            adjacency[source].append(target)
            reverse[target].append(source)

    visited: set[str] = set()
    finish_order: list[str] = []
    for start in nodes:
        if start in visited:
            continue
        visited.add(start)
        stack = [(start, iter(adjacency[start]))]
        while stack:
            node, neighbors = stack[-1]
            try:
                neighbor = next(neighbors)
            except StopIteration:
                finish_order.append(node)
                stack.pop()
                continue
            if neighbor not in visited:
                visited.add(neighbor)
                stack.append((neighbor, iter(adjacency[neighbor])))

    assigned: set[str] = set()
    cycles: list[dict[str, list[str]]] = []
    for start in reversed(finish_order):
        if start in assigned:
            continue
        component: list[str] = []
        pending = [start]
        assigned.add(start)
        while pending:
            node = pending.pop()
            component.append(node)
            for neighbor in reverse[node]:
                if neighbor not in assigned:
                    assigned.add(neighbor)
                    pending.append(neighbor)
        if len(component) > 1 or start in adjacency[start]:
            cycles.append({"images": sorted(component)})
    return sorted(cycles, key=lambda cycle: cycle["images"])


def _path_key(path: str | Path) -> str:
    """Normalize a supplied filesystem path without opening or following it."""
    return os.path.normcase(os.path.abspath(os.fspath(path)))


def _compatible_path_candidates(path_index, candidate_path, source):
    candidates = path_index.get(_path_key(candidate_path), [])
    compatible = [candidate for candidate in candidates
                  if candidate["cpu_type"] == source["cpu_type"]
                  and candidate["cpu_subtype"] == source["cpu_subtype"]]
    if len(compatible) == 1: return compatible, "match"
    if len(compatible) > 1: return compatible, "ambiguous"
    if candidates: return [], "architecture_mismatch"
    return [], "missing"


def _expand_loader_relative(value: str, image: dict[str, Any]) -> Path | None:
    prefix = "@loader_path/"
    if not value.startswith(prefix): return None
    return Path(image["path"]).parent / value[len(prefix):]


def analyze_files(paths: list[str | Path]) -> dict[str, Any]:
    """Inventory dependencies for explicitly supplied files only."""
    if not paths: raise ValueError("at least one Mach-O input file is required")
    files: list[dict[str, Any]] = []
    images: list[dict[str, Any]] = []
    for supplied in paths:
        path = Path(supplied).expanduser().resolve()
        try: records = _images_for(path)
        except (OSError, MachOParseError) as exc:
            files.append({"path": str(path), "status": "error", "error": str(exc)})
            continue
        files.append({"path": str(path), "status": "parsed", "slice_count": len(records)})
        images.extend(records)

    install_name_index: dict[str, list[dict[str, Any]]] = {}
    basename_index: dict[str, list[dict[str, Any]]] = {}
    path_index: dict[str, list[dict[str, Any]]] = {}
    for image in images:
        install_name = image["install_name"]
        if install_name:
            install_name_index.setdefault(install_name, []).append(image)
            basename_index.setdefault(PurePosixPath(install_name).name, []).append(image)
        path_index.setdefault(_path_key(image["path"]), []).append(image)

    edges: list[dict[str, Any]] = []
    for image in images:
        for dependency in image["dependencies"]:
            edge = {"source": image["id"], "dependency": dependency, "target": None,
                    "resolution": "unresolved",
                    "note": "No matching explicitly supplied image was found."}
            if dependency.startswith(SYSTEM_PREFIXES):
                edge.update(resolution="system_dependency",
                            note="System path recorded only; the file was not accessed.")
            elif dependency.startswith("@executable_path/"):
                edge.update(resolution="requires_dyld_context",
                            note="The main executable path is unknown; this token is not expanded.")
            elif dependency.startswith("@loader_path/"):
                expanded = _expand_loader_relative(dependency, image)
                candidates, match = _compatible_path_candidates(path_index, expanded, image)
                if match == "match":
                    edge.update(target=candidates[0]["id"], resolution="resolved_loader_path",
                                note="Lexical @loader_path expansion matches one supplied image with the same architecture.")
                elif match == "ambiguous": edge.update(resolution="ambiguous", note="Multiple supplied images match the expanded loader path.")
                elif match == "architecture_mismatch": edge.update(resolution="architecture_mismatch", note="The expanded loader path matches a supplied image with a different architecture.")
                else: edge.update(resolution="requires_dyld_context", note="The expanded loader path does not identify an image among supplied inputs.")
            elif dependency.startswith("@rpath/"):
                exact_candidates = install_name_index.get(dependency, [])
                exact_compatible = [item for item in exact_candidates
                                    if item["cpu_type"] == image["cpu_type"]
                                    and item["cpu_subtype"] == image["cpu_subtype"]]
                if len(exact_compatible) == 1:
                    edge.update(target=exact_compatible[0]["id"], resolution="resolved_exact",
                                note="Exact LC_ID_DYLIB install-name and CPU type/subtype match among supplied images.")
                    edges.append(edge)
                    continue
                if len(exact_compatible) > 1:
                    edge.update(resolution="ambiguous", note="Multiple supplied images have the exact install name and matching architecture.")
                    edges.append(edge)
                    continue
                if exact_candidates:
                    edge.update(resolution="architecture_mismatch", note="An exact install-name match exists, but no supplied image has the same architecture.")
                    edges.append(edge)
                    continue
                suffix = dependency[len("@rpath/"):]; resolved = False; needs_context = False
                for runpath in image["rpaths"]:
                    expanded_runpath = _expand_loader_relative(runpath, image)
                    if expanded_runpath is None:
                        needs_context = True
                        continue
                    candidates, match = _compatible_path_candidates(path_index, expanded_runpath / suffix, image)
                    if match == "match":
                        edge.update(target=candidates[0]["id"], resolution="resolved_rpath",
                                    note="The first matching LC_RPATH expansion identifies one supplied image with the same architecture.")
                        resolved = True; break
                    if match == "ambiguous":
                        edge.update(resolution="ambiguous", note="The first matching LC_RPATH expansion identifies multiple supplied images.")
                        resolved = True; break
                    if match == "architecture_mismatch":
                        edge.update(resolution="architecture_mismatch", note="The first matching LC_RPATH expansion identifies a supplied image with a different architecture.")
                        resolved = True; break
                if not resolved:
                    if basename_index.get(PurePosixPath(dependency).name):
                        edge.update(resolution="candidate_only", note="A basename candidate exists, but no ordered runpath expansion confirmed its filesystem path.")
                    elif needs_context or not image["rpaths"]:
                        edge.update(resolution="requires_rpath_expansion", note="Ordered LC_RPATH evaluation requires an unsupported absolute or executable-relative search root.")
            else:
                candidates = install_name_index.get(dependency, [])
                if candidates:
                    compatible = [item for item in candidates if item["cpu_type"] == image["cpu_type"] and item["cpu_subtype"] == image["cpu_subtype"]]
                    if len(compatible) == 1:
                        edge.update(target=compatible[0]["id"], resolution="resolved_exact",
                                    note="Exact install-name and CPU type/subtype match within supplied inputs.")
                    elif len(compatible) > 1: edge.update(resolution="ambiguous", note="Multiple supplied images match this dependency and architecture.")
                    else: edge.update(resolution="architecture_mismatch", note="A name match exists, but no supplied slice has the same CPU type/subtype.")
            edges.append(edge)

    return {"schema_version": 3, "analysis_mode": "static_metadata_only",
            "resolution_scope": "explicit_input_files_only", "files": files, "images": images,
            "dependencies": edges, "dependency_cycles": _find_dependency_cycles(images, edges),
            "limitations": [
                "Embedded dependency paths are never opened or followed.",
                "No library is loaded and no binary code is executed.",
                "Exact install-name matches are resolved only among explicitly supplied images.",
                "@loader_path is expanded lexically and matched only against supplied image paths.",
                "@rpath is evaluated in LC_RPATH order only for @loader_path-relative runpaths and supplied image paths.",
                "@executable_path and absolute @rpath roots require dyld installation context and are not guessed.",
                "System dependencies are classified by path prefix and are not verified on disk.",
                "Dependency cycles include exact, loader-path, and runpath edges confirmed among supplied images.",
                "This is not a dyld implementation and does not prove runtime loadability."
            ]}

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
