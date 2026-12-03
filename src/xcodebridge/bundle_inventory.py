"""Read-only inventory of an explicitly supplied Xcode-style application bundle.

The scanner records filesystem metadata and Mach-O magic only. It never follows
symlinks, opens embedded dependency paths, loads libraries, or executes code.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from collections import Counter
from pathlib import Path
from typing import Any

from xcodebridge.macho import FAT_MAGICS, THIN_MAGICS


BUNDLE_SUFFIXES = {
    ".app": "application_bundle",
    ".framework": "framework_bundle",
    ".xpc": "xpc_service_bundle",
    ".appex": "app_extension_bundle",
    ".bundle": "resource_bundle",
    ".plugin": "plugin_bundle",
    ".kext": "kernel_extension_bundle",
    ".dSYM": "debug_symbols_bundle",
    ".xcframework": "xcframework_bundle",
    ".xctest": "test_bundle",
}

FILE_SUFFIXES = {
    ".dylib": "dynamic_library_candidate",
    ".tbd": "text_stub_library",
    ".plist": "property_list",
    ".nib": "interface_resource",
    ".storyboardc": "interface_resource",
    ".car": "asset_catalog",
    ".metallib": "metal_library",
    ".swiftmodule": "swift_module",
    ".swiftdoc": "swift_documentation",
    ".swiftinterface": "swift_interface",
    ".a": "static_archive_candidate",
    ".map": "linker_map",
}

MACHO_MAGICS = set(THIN_MAGICS) | set(FAT_MAGICS)


def _classify_file(path: Path) -> str:
    try:
        with path.open("rb") as stream:
            magic = stream.read(4)
    except OSError:
        return "unreadable_file"
    if magic in MACHO_MAGICS:
        return "macho_binary"
    return FILE_SUFFIXES.get(path.suffix, "other_file")


def _bundle_kind(name: str) -> str | None:
    return BUNDLE_SUFFIXES.get(Path(name).suffix)


def _path_roles(relative_path: str) -> list[str]:
    parts = relative_path.split("/")
    roles: list[str] = []
    joined = "/".join(parts)
    role_patterns = (
        ("Frameworks", "frameworks"),
        ("SharedFrameworks", "shared_frameworks"),
        ("PrivateFrameworks", "private_frameworks"),
        ("PlugIns", "plugins"),
        ("Services", "services"),
        ("Toolchains", "toolchains"),
        ("Platforms", "platforms"),
        ("SDKs", "sdks"),
        ("Resources", "resources"),
    )
    for component, role in role_patterns:
        if component in parts:
            roles.append(role)
    if joined.startswith("Contents/Developer/Applications/"):
        roles.append("developer_application")
    elif joined.startswith("Contents/Developer/"):
        roles.append("developer_directory")
    elif joined.startswith("Contents/"):
        roles.append("application_contents")
    return roles


def inventory_bundle(
    bundle_path: str | Path,
    *,
    max_entries: int = 250_000,
    max_depth: int = 64,
) -> dict[str, Any]:
    """Inventory one directory tree without following symlinks."""
    if not isinstance(max_entries, int) or isinstance(max_entries, bool) or max_entries < 1:
        raise ValueError("max_entries must be a positive integer")
    if not isinstance(max_depth, int) or isinstance(max_depth, bool) or max_depth < 0:
        raise ValueError("max_depth must be a non-negative integer")

    root = Path(bundle_path).expanduser()
    if root.is_symlink():
        raise ValueError("bundle root must not be a symbolic link")
    root = root.resolve()
    if not root.exists() or not root.is_dir():
        raise ValueError(f"bundle root is not a directory: {root}")

    entries: list[dict[str, Any]] = []
    errors: list[dict[str, str]] = []
    truncated_reasons: list[str] = []
    stack: list[tuple[Path, int]] = [(root, 0)]
    visited = 0

    while stack:
        directory, depth = stack.pop()
        try:
            children = sorted(os.scandir(directory), key=lambda item: item.name, reverse=True)
        except OSError as exc:
            errors.append({
                "path": directory.relative_to(root).as_posix() or ".",
                "error": str(exc),
            })
            continue

        pending_directories: list[tuple[Path, int]] = []
        for child in children:
            if visited >= max_entries:
                truncated_reasons.append("max_entries_reached")
                stack.clear()
                break
            visited += 1
            child_path = Path(child.path)
            relative = child_path.relative_to(root).as_posix()
            try:
                if child.is_symlink():
                    entries.append({
                        "path": relative,
                        "kind": "symlink_skipped",
                        "roles": _path_roles(relative),
                    })
                elif child.is_dir(follow_symlinks=False):
                    bundle_kind = _bundle_kind(child.name)
                    if bundle_kind:
                        entries.append({
                            "path": relative,
                            "kind": bundle_kind,
                            "roles": _path_roles(relative),
                        })
                    if depth >= max_depth:
                        truncated_reasons.append("max_depth_reached")
                    else:
                        pending_directories.append((child_path, depth + 1))
                elif child.is_file(follow_symlinks=False):
                    try:
                        size = child.stat(follow_symlinks=False).st_size
                    except OSError:
                        size = None
                    entries.append({
                        "path": relative,
                        "kind": _classify_file(child_path),
                        "size_bytes": size,
                        "roles": _path_roles(relative),
                    })
                else:
                    entries.append({
                        "path": relative,
                        "kind": "other_filesystem_entry",
                        "roles": _path_roles(relative),
                    })
            except OSError as exc:
                errors.append({"path": relative, "error": str(exc)})

        stack.extend(pending_directories)

    entries.sort(key=lambda item: item["path"])
    counts = Counter(item["kind"] for item in entries)
    return {
        "schema_version": 1,
        "analysis_mode": "read_only_filesystem_inventory",
        "root": str(root),
        "status": "partial" if truncated_reasons or errors else "complete",
        "limits": {"max_entries": max_entries, "max_depth": max_depth},
        "summary": {
            "entries_recorded": len(entries),
            "files_by_kind": dict(sorted(counts.items())),
            "errors": len(errors),
            "truncated_reasons": sorted(set(truncated_reasons)),
        },
        "entries": entries,
        "errors": errors,
        "limitations": [
            "Only filesystem names, entry types, file sizes, and four-byte file magic are inspected.",
            "Symbolic links are recorded but never followed.",
            "Mach-O files are identified by magic only; their load commands and dependencies are not parsed in this stage.",
            "No embedded dependency path is opened or resolved.",
            "No library is loaded and no executable code is run.",
            "A partial report is not a complete inventory.",
            "This scanner does not establish whether Xcode can run on Windows.",
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Create a read-only inventory of an Xcode-style application bundle."
    )
    parser.add_argument("bundle", type=Path, help="explicit application bundle directory")
    parser.add_argument("--max-entries", type=int, default=250_000)
    parser.add_argument("--max-depth", type=int, default=64)
    parser.add_argument("--output", type=Path, help="write JSON report to this path")
    args = parser.parse_args(argv)

    try:
        report = inventory_bundle(
            args.bundle, max_entries=args.max_entries, max_depth=args.max_depth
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
