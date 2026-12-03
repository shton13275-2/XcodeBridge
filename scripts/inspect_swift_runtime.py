"""Inventory and resolve PE dependencies against a native Windows Swift toolchain.

The report describes the installed Windows toolchain only. It does not claim ABI
compatibility with Apple's Darwin Swift runtime or Apple frameworks.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any


def _load_json(path: Path) -> Any:
    try:
        return json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"cannot read JSON file {path}: {exc}") from exc


def _path_entries(values: Any, label: str) -> list[dict[str, Any]]:
    if not isinstance(values, list):
        raise ValueError(f"target info field {label} must be an array")
    entries = []
    for value in values:
        if not isinstance(value, str) or not value.strip():
            raise ValueError(f"target info field {label} contains a non-string path")
        candidate = Path(value)
        entries.append({"path": value, "exists": candidate.is_dir()})
    return entries


def _dependency_names(text: str) -> list[str]:
    names = set()
    for line in text.splitlines():
        value = line.strip()
        if re.fullmatch(r"[A-Za-z0-9_.+-]+\.dll", value, flags=re.IGNORECASE):
            names.add(value.lower())
    return sorted(names)


def _resolve_dependencies(names: list[str], runtime_paths: list[str]) -> list[dict[str, Any]]:
    """Resolve imported DLL basenames only against existing compiler runtime paths."""
    indexes: dict[str, list[str]] = {}
    for raw_path in runtime_paths:
        directory = Path(raw_path)
        if not directory.is_dir():
            continue
        try:
            for candidate in directory.iterdir():
                if candidate.is_file() and candidate.suffix.lower() == ".dll":
                    indexes.setdefault(candidate.name.lower(), []).append(str(candidate))
        except OSError:
            # An inaccessible path is not evidence that a dependency is absent.
            continue

    results = []
    for name in names:
        candidates = sorted(set(indexes.get(name.lower(), [])))
        if candidates:
            status = "found_in_swift_runtime_paths"
        elif name.lower().startswith(("api-ms-win-", "ext-ms-win-")):
            status = "windows_api_set_not_resolved_by_swift_inventory"
        else:
            status = "not_found_in_swift_runtime_paths"
        results.append({
            "name": name.lower(),
            "status": status,
            "candidates": candidates,
        })
    return results


def build_report(
    target_info: dict[str, Any],
    dependency_text: str = "",
    runtime_dll_names: list[str] | None = None,
) -> dict[str, Any]:
    if not isinstance(target_info, dict):
        raise ValueError("Swift target info must be a JSON object")
    target = target_info.get("target")
    paths = target_info.get("paths")
    if not isinstance(target, dict) or not isinstance(paths, dict):
        raise ValueError("Swift target info must contain target and paths objects")

    triple = target.get("triple")
    if not isinstance(triple, str) or not triple:
        raise ValueError("Swift target info is missing target.triple")

    raw_runtime_paths = paths.get("runtimeLibraryPaths")
    runtime_paths = _path_entries(raw_runtime_paths, "paths.runtimeLibraryPaths")
    runtime_path_strings = [entry["path"] for entry in runtime_paths]
    # swiftc -print-target-info currently spells this field
    # runtimeLibraryImportPaths. Accept the shorter legacy spelling too.
    import_path_values = paths.get("runtimeLibraryImportPaths")
    if import_path_values is None:
        import_path_values = paths.get("runtimeImportPaths", [])
    import_paths = _path_entries(import_path_values, "paths.runtimeLibraryImportPaths")
    resource_path = paths.get("runtimeResourcePath")
    if resource_path is not None and not isinstance(resource_path, str):
        raise ValueError("target info field paths.runtimeResourcePath must be a string or null")

    dll_names = sorted({
        name.lower() for name in (runtime_dll_names or [])
        if isinstance(name, str) and name.lower().endswith(".dll")
    })
    dependencies = _dependency_names(dependency_text)
    return {
        "schema_version": 2,
        "compiler_version": target_info.get("compilerVersion"),
        "target_triple": triple,
        "runtime_library_paths": runtime_paths,
        "runtime_import_paths": import_paths,
        "runtime_resource_path": (
            {"path": resource_path, "exists": Path(resource_path).is_dir()}
            if resource_path else None
        ),
        "pe_import_dependencies": dependencies,
        "pe_dependency_resolution": _resolve_dependencies(dependencies, runtime_path_strings),
        "runtime_dll_inventory": dll_names,
        "evidence_scope": (
            "Windows Swift toolchain metadata and PE dependency resolution against "
            "compiler-reported runtime library paths only; not Apple Swift ABI or "
            "framework compatibility evidence."
        ),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target-info", required=True, type=Path)
    parser.add_argument("--dependencies", type=Path)
    parser.add_argument("--runtime-dlls", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)

    try:
        target_info = _load_json(args.target_info)
        dependency_text = (
            args.dependencies.read_text(encoding="utf-8-sig")
            if args.dependencies else ""
        )
        runtime_dlls = _load_json(args.runtime_dlls) if args.runtime_dlls else []
        if not isinstance(runtime_dlls, list):
            raise ValueError("runtime DLL inventory must be a JSON array")
        report = build_report(target_info, dependency_text, runtime_dlls)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    resolved = sum(
        item["status"] == "found_in_swift_runtime_paths"
        for item in report["pe_dependency_resolution"]
    )
    print(f"Swift runtime inventory written: {args.output}")
    print(f"Target triple: {report['target_triple']}")
    print(f"Existing runtime library paths: {sum(item['exists'] for item in report['runtime_library_paths'])}")
    print(f"Runtime import paths: {len(report['runtime_import_paths'])}")
    print(f"PE import dependencies: {len(report['pe_import_dependencies'])}")
    print(f"PE imports found in Swift runtime paths: {resolved}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
