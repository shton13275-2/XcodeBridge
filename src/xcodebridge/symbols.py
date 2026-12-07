"""Metadata-only resolver for chained Mach-O import records.

Only caller-supplied parsed images are inspected. This module never follows
embedded paths, opens dependency files, maps images, computes live addresses,
applies addends, invokes resolver functions, or executes code.
"""
from __future__ import annotations

from collections.abc import Mapping
from typing import Any

from xcodebridge.macho import ThinImage

DEFAULT_MAX_REEXPORT_HOPS = 32
MAX_REEXPORT_HOPS = 256


def _is_compatible_image(source: ThinImage, candidate: ThinImage) -> bool:
    """Require an exact CPU type/subtype match for this conservative stage."""
    return source.cpu_type == candidate.cpu_type and source.cpu_subtype == candidate.cpu_subtype


def _build_export_index(image: ThinImage) -> dict[str, list[dict[str, Any]]]:
    """Index distinct export records once per image across supported trie sources."""
    index: dict[str, list[dict[str, Any]]] = {}
    for command in image.commands:
        details = command.details
        direct_exports = details.get("exports", [])
        streams = details.get("streams", {})
        export_stream = streams.get("export", {}) if isinstance(streams, dict) else {}
        stream_exports = export_stream.get("symbols", []) if isinstance(export_stream, dict) else []
        for records in (direct_exports, stream_exports):
            if not isinstance(records, list):
                continue
            for record in records:
                if not isinstance(record, dict):
                    continue
                name = record.get("name")
                if not isinstance(name, str):
                    continue
                matches = index.setdefault(name, [])
                if not any(record == existing for existing in matches):
                    matches.append(record)
    return index


def _walk_export(
    source_image: ThinImage,
    current_image: ThinImage,
    symbol_name: str,
    provider: str,
    dependency_images: Mapping[str, ThinImage],
    export_indexes: dict[int, dict[str, list[dict[str, Any]]]],
    visited: set[tuple[int, str]],
    reexport_chain: list[dict[str, str]],
    hops: int,
    max_reexport_hops: int,
) -> dict[str, Any]:
    """Find a terminal export, following only explicitly supplied re-export images."""
    marker = (id(current_image), symbol_name)
    if marker in visited:
        return {"status": "reexport_cycle", "provider": provider, "reexport_chain": list(reexport_chain)}
    visited.add(marker)

    export_index = export_indexes.get(id(current_image))
    if export_index is None:
        export_index = _build_export_index(current_image)
        export_indexes[id(current_image)] = export_index
    candidates = export_index.get(symbol_name, [])
    if not candidates:
        return {"status": "symbol_not_found", "provider": provider, "reexport_chain": list(reexport_chain)}
    if len(candidates) > 1:
        return {"status": "ambiguous_export", "provider": provider, "reexport_chain": list(reexport_chain)}

    export = candidates[0]
    if not export.get("reexport", False):
        return {
            "status": "resolved_export_metadata",
            "provider": provider,
            "export": dict(export),
            "resolved_symbol_name": symbol_name,
            "reexport_chain": list(reexport_chain),
        }

    if hops >= max_reexport_hops:
        return {"status": "reexport_depth_limit", "provider": provider, "reexport_chain": list(reexport_chain)}

    ordinal = export.get("ordinal")
    if isinstance(ordinal, bool) or not isinstance(ordinal, int) or ordinal < 1:
        return {"status": "reexport_ordinal_invalid", "provider": provider, "reexport_chain": list(reexport_chain)}
    if ordinal > len(current_image.dylibs):
        return {"status": "reexport_ordinal_out_of_range", "provider": provider, "reexport_chain": list(reexport_chain)}

    dependency_path = current_image.dylibs[ordinal - 1]
    target_image = dependency_images.get(dependency_path)
    next_chain = list(reexport_chain)
    next_chain.append({"provider": provider, "symbol_name": symbol_name, "dependency_path": dependency_path})
    if target_image is None:
        return {
            "status": "reexport_dependency_image_not_supplied",
            "provider": provider,
            "dependency_path": dependency_path,
            "reexport_chain": next_chain,
        }
    if not _is_compatible_image(source_image, target_image):
        return {
            "status": "reexport_dependency_architecture_mismatch",
            "provider": provider,
            "dependency_path": dependency_path,
            "reexport_chain": next_chain,
        }

    imported_name = export.get("import_name", "")
    if not isinstance(imported_name, str):
        return {
            "status": "reexport_import_name_invalid",
            "provider": provider,
            "dependency_path": dependency_path,
            "reexport_chain": next_chain,
        }
    next_symbol_name = imported_name if imported_name else symbol_name
    return _walk_export(
        source_image, target_image, next_symbol_name, dependency_path,
        dependency_images, export_indexes, visited, next_chain, hops + 1, max_reexport_hops,
    )


def resolve_chained_import_bindings(
    image: ThinImage,
    dependency_images: Mapping[str, ThinImage] | None = None,
    *,
    main_executable: ThinImage | None = None,
    max_reexport_hops: int = DEFAULT_MAX_REEXPORT_HOPS,
) -> list[dict[str, Any]]:
    """Resolve chained imports against explicitly supplied parsed export metadata.

    dependency_images is keyed by exact load-command dependency paths from the
    relevant image's ordered dylibs list. The same mapping is used for re-exports.
    This function never opens paths or performs filesystem discovery.
    """
    if not isinstance(image, ThinImage):
        raise TypeError("image must be a parsed ThinImage")
    if dependency_images is None:
        dependency_images = {}
    if not isinstance(dependency_images, Mapping):
        raise TypeError("dependency_images must be a mapping of paths to ThinImage objects")
    for path, candidate in dependency_images.items():
        if not isinstance(path, str) or not path:
            raise ValueError("dependency image keys must be non-empty load-command paths")
        if not isinstance(candidate, ThinImage):
            raise TypeError("dependency image values must be parsed ThinImage objects")
    if main_executable is not None and not isinstance(main_executable, ThinImage):
        raise TypeError("main_executable must be a parsed ThinImage or None")
    if (
        isinstance(max_reexport_hops, bool)
        or not isinstance(max_reexport_hops, int)
        or max_reexport_hops < 0
        or max_reexport_hops > MAX_REEXPORT_HOPS
    ):
        raise ValueError(f"max_reexport_hops must be between 0 and {MAX_REEXPORT_HOPS}")

    results: list[dict[str, Any]] = []
    export_indexes: dict[int, dict[str, list[dict[str, Any]]]] = {}
    for command_index, command in enumerate(image.commands):
        chained = command.details.get("chained_fixups")
        if not isinstance(chained, dict):
            continue
        imports = chained.get("import_bindings", [])
        if not isinstance(imports, list):
            continue

        for fallback_index, imported in enumerate(imports):
            if not isinstance(imported, dict):
                continue
            ordinal = imported.get("library_ordinal")
            symbol_name = imported.get("symbol_name")
            weak_import = bool(imported.get("weak_import", False))
            result: dict[str, Any] = {
                "command_index": command_index,
                "import_index": imported.get("import_index", fallback_index),
                "library_ordinal": ordinal,
                "symbol_name": symbol_name,
                "weak_import": weak_import,
                "addend": imported.get("addend", 0),
                "scope": "unknown",
                "status": "unresolved",
                "resolved": False,
                "resolution_mode": "metadata_only",
                "reexport_chain": [],
            }

            if not isinstance(symbol_name, str) or not symbol_name:
                result["status"] = "symbol_name_unavailable"
                results.append(result)
                continue
            if isinstance(ordinal, bool) or not isinstance(ordinal, int):
                result["status"] = "library_ordinal_invalid"
                results.append(result)
                continue

            if ordinal == 0:
                result["scope"] = "self"
                lookup = _walk_export(image, image, symbol_name, "self", dependency_images, export_indexes, set(), [], 0, max_reexport_hops)
            elif ordinal == -1:
                result["scope"] = "main_executable"
                if main_executable is None:
                    result["status"] = "main_executable_not_supplied"
                    results.append(result)
                    continue
                if not _is_compatible_image(image, main_executable):
                    result["status"] = "main_executable_architecture_mismatch"
                    results.append(result)
                    continue
                lookup = _walk_export(
                    image, main_executable, symbol_name, "main_executable",
                    dependency_images, export_indexes, set(), [], 0, max_reexport_hops,
                )
            elif ordinal in {-2, -3}:
                result["scope"] = "flat_lookup" if ordinal == -2 else "weak_lookup"
                result["status"] = "runtime_lookup_required"
                results.append(result)
                continue
            elif ordinal > 0:
                result["scope"] = "dependency"
                dependency_index = ordinal - 1
                result["dependency_index"] = dependency_index
                if dependency_index >= len(image.dylibs):
                    result["status"] = "dependency_ordinal_out_of_range"
                    results.append(result)
                    continue
                dependency_path = image.dylibs[dependency_index]
                result["dependency_path"] = dependency_path
                target_image = dependency_images.get(dependency_path)
                if target_image is None:
                    result["status"] = "dependency_image_not_supplied"
                    results.append(result)
                    continue
                if not _is_compatible_image(image, target_image):
                    result["status"] = "dependency_architecture_mismatch"
                    results.append(result)
                    continue
                lookup = _walk_export(
                    image, target_image, symbol_name, dependency_path,
                    dependency_images, export_indexes, set(), [], 0, max_reexport_hops,
                )
            else:
                result["status"] = "unsupported_special_ordinal"
                results.append(result)
                continue

            status = lookup["status"]
            if status == "symbol_not_found" and weak_import:
                status = "weak_symbol_not_found"
            result["status"] = status
            result["resolved"] = status == "resolved_export_metadata"
            for key in ("provider", "export", "resolved_symbol_name", "dependency_path", "reexport_chain"):
                if key in lookup:
                    result[key] = lookup[key]
            results.append(result)
    return results
