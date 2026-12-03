#!/usr/bin/env python3
"""Compare observed Windows and Darwin Swift toolchain metadata.

This is an evidence inventory, not an ABI compatibility test.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any


def load_json(path: Path) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"cannot read JSON object from {path}: {exc}") from exc
    if not isinstance(value, dict):
        raise ValueError(f"{path} must contain a JSON object")
    return value


def semantic_version(value: Any) -> str | None:
    if not isinstance(value, str):
        return None
    match = re.search(r"\b(\d+\.\d+\.\d+)\b", value)
    return match.group(1) if match else None


def target_fields(target_info: dict[str, Any]) -> dict[str, Any]:
    target = target_info.get("target")
    if not isinstance(target, dict):
        raise ValueError("target info is missing target object")
    triple = target.get("triple")
    if not isinstance(triple, str) or not triple:
        raise ValueError("target info is missing target.triple")
    return {
        "triple": triple,
        "platform": target.get("platform"),
        "architecture": target.get("arch") or triple.split("-", 1)[0],
        "pointer_width_bits": target.get("pointerWidthInBits"),
    }


def path_inventory(target_info: dict[str, Any]) -> list[dict[str, Any]]:
    paths = target_info.get("paths")
    if not isinstance(paths, dict):
        raise ValueError("target info is missing paths object")
    values = paths.get("runtimeLibraryPaths", [])
    if not isinstance(values, list):
        raise ValueError("paths.runtimeLibraryPaths must be an array")
    result = []
    for value in values:
        if not isinstance(value, str) or not value.strip():
            raise ValueError("runtimeLibraryPaths contains an invalid entry")
        candidate = Path(value)
        result.append({"path": value, "exists": candidate.is_dir()})
    return result


def macho_dependency_names(text: str) -> list[str]:
    dependencies = set()
    for line in text.splitlines():
        value = line.strip()
        if " (compatibility version " in value:
            dependencies.add(value.split(" (compatibility version ", 1)[0])
    return sorted(dependencies)


def build_comparison(
    windows_inventory: dict[str, Any],
    darwin_target_info: dict[str, Any],
    darwin_dependency_text: str,
) -> dict[str, Any]:
    windows_version = windows_inventory.get("compiler_version")
    darwin_version = darwin_target_info.get("compilerVersion")
    windows_triple = windows_inventory.get("target_triple")
    if not isinstance(windows_triple, str) or not windows_triple:
        raise ValueError("Windows inventory is missing target_triple")

    darwin_target = target_fields(darwin_target_info)
    windows_arch = windows_triple.split("-", 1)[0]
    windows_dependencies = windows_inventory.get("pe_import_dependencies", [])
    if not isinstance(windows_dependencies, list) or not all(
        isinstance(item, str) for item in windows_dependencies
    ):
        raise ValueError("Windows pe_import_dependencies must be an array of strings")

    darwin_dependencies = macho_dependency_names(darwin_dependency_text)
    windows_swift_imports = sorted(
        item for item in windows_dependencies
        if item.lower().startswith(("swift", "foundation"))
    )
    darwin_swift_imports = sorted(
        item for item in darwin_dependencies
        if Path(item).name.lower().startswith("libswift")
    )
    darwin_framework_imports = sorted(
        item for item in darwin_dependencies if ".framework/" in item
    )

    windows_runtime_paths = windows_inventory.get("runtime_library_paths", [])
    if not isinstance(windows_runtime_paths, list):
        raise ValueError("Windows runtime_library_paths must be an array")

    windows_semver = semantic_version(windows_version)
    darwin_semver = semantic_version(darwin_version)
    return {
        "schema_version": 1,
        "compiler": {
            "windows": windows_version,
            "darwin": darwin_version,
            "semantic_versions_match": (
                windows_semver is not None and windows_semver == darwin_semver
            ),
            "windows_semantic_version": windows_semver,
            "darwin_semantic_version": darwin_semver,
        },
        "targets": {
            "windows": {
                "triple": windows_triple,
                "platform": "windows",
                "architecture": windows_arch,
            },
            "darwin": darwin_target,
            "architecture_matches": windows_arch == darwin_target["architecture"],
        },
        "binary_formats": {"windows": "PE/COFF", "darwin": "Mach-O"},
        "runtime_library_paths": {
            "windows": windows_runtime_paths,
            "darwin": path_inventory(darwin_target_info),
        },
        "dependencies": {
            "windows_pe_imports": sorted(set(item.lower() for item in windows_dependencies)),
            "windows_swift_and_foundation_imports": windows_swift_imports,
            "darwin_macho_load_commands": darwin_dependencies,
            "darwin_swift_runtime_imports": darwin_swift_imports,
            "darwin_framework_imports": darwin_framework_imports,
        },
        "interpretation": {
            "same_compiler_release": (
                windows_semver is not None and windows_semver == darwin_semver
            ),
            "same_architecture": windows_arch == darwin_target["architecture"],
            "abi_compatibility_established": False,
            "scope": (
                "Observed toolchain metadata and dependencies for one Foundation probe. "
                "Different executable formats and platform runtimes are recorded; "
                "this comparison does not establish Swift ABI, Apple framework, "
                "Objective-C runtime, dyld, or Xcode compatibility."
            ),
        },
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windows-inventory", required=True, type=Path)
    parser.add_argument("--darwin-target-info", required=True, type=Path)
    parser.add_argument("--darwin-dependencies", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        windows = load_json(args.windows_inventory)
        darwin = load_json(args.darwin_target_info)
        dependencies = args.darwin_dependencies.read_text(encoding="utf-8-sig")
        report = build_comparison(windows, darwin, dependencies)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(f"Swift platform comparison written: {args.output}")
    print(f"Same compiler release: {report['compiler']['semantic_versions_match']}")
    print(f"Same architecture: {report['targets']['architecture_matches']}")
    print("ABI compatibility established: no")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
