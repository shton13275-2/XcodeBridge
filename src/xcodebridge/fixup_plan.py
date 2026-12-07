"""Metadata-only planning for decoded Mach-O chained fixup locations.

This module joins already-decoded pointer words to their chained import records
and the export metadata resolver. It deliberately does not calculate runtime
addresses, combine addends, authenticate pointers, write memory, or execute code.
"""
from __future__ import annotations

from collections.abc import Mapping
from typing import Any

from xcodebridge.macho import ThinImage
from xcodebridge.symbols import resolve_chained_import_bindings

SUPPORTED_POINTER_FORMATS = {1, 2, 6, 9, 12, 13}


def build_chained_fixup_plan(
    image: ThinImage,
    dependency_images: Mapping[str, ThinImage] | None = None,
    *,
    main_executable: ThinImage | None = None,
) -> dict[str, Any]:
    """Build a read-only plan linking decoded chain words to symbol metadata.

    The ordinal in a decoded bind pointer is an index into that command's
    chained-import table. It is not the dylib library ordinal stored inside the
    selected import record. Those two ordinal namespaces are kept distinct.

    Returned bind entries preserve pointer addends and import-table addends as
    separate fields. They also preserve whether the pointer uses authenticated
    binding, because authenticated ARM64E bind layouts do not contain an
    embedded pointer addend. Neither kind is converted into a runtime pointer
    or applied to image memory.
    """
    if not isinstance(image, ThinImage):
        raise TypeError("image must be a parsed ThinImage")

    resolutions = resolve_chained_import_bindings(
        image,
        dependency_images,
        main_executable=main_executable,
    )
    resolutions_by_key: dict[tuple[int, int], list[dict[str, Any]]] = {}
    for resolution in resolutions:
        command_index = resolution.get("command_index")
        import_index = resolution.get("import_index")
        if (
            isinstance(command_index, int) and not isinstance(command_index, bool)
            and isinstance(import_index, int) and not isinstance(import_index, bool)
        ):
            resolutions_by_key.setdefault((command_index, import_index), []).append(resolution)

    entries: list[dict[str, Any]] = []
    segments: list[dict[str, Any]] = []
    seen_locations: set[int] = set()
    bind_count = 0
    rebase_count = 0
    unsupported_count = 0

    for command_index, command in enumerate(image.commands):
        chained = command.details.get("chained_fixups")
        if not isinstance(chained, dict):
            continue

        imports = chained.get("imports", [])
        if not isinstance(imports, list):
            imports = []
        imports_by_index: dict[int, list[dict[str, Any]]] = {}
        for fallback_index, imported in enumerate(imports):
            if not isinstance(imported, dict):
                continue
            import_index = imported.get("index", fallback_index)
            if isinstance(import_index, int) and not isinstance(import_index, bool):
                imports_by_index.setdefault(import_index, []).append(imported)

        starts_segments = chained.get("segments", [])
        if not isinstance(starts_segments, list):
            continue

        for starts_info in starts_segments:
            if not isinstance(starts_info, dict):
                continue
            segment_index = starts_info.get("segment_index")
            pointer_format = starts_info.get("pointer_format")
            page_chains = starts_info.get("page_start_chains", [])
            decoded_chains = starts_info.get("page_start_chains_decoded")

            if pointer_format not in SUPPORTED_POINTER_FORMATS:
                segment_status = "unsupported_pointer_format"
            elif not page_chains or not any(page_chains):
                segment_status = "no_chain_starts"
            elif not isinstance(decoded_chains, list):
                segment_status = "chain_words_not_decoded"
            else:
                segment_status = "decoded"

            segments.append({
                "command_index": command_index,
                "segment_index": segment_index,
                "pointer_format": pointer_format,
                "pointer_format_name": starts_info.get("pointer_format_name"),
                "page_size": starts_info.get("page_size"),
                "page_count": starts_info.get("page_count"),
                "status": segment_status,
            })
            if segment_status != "decoded":
                continue

            for current_chain_index, chain in enumerate(decoded_chains):
                if not isinstance(chain, dict):
                    continue
                words = chain.get("words", [])
                if not isinstance(words, list):
                    continue
                for word_index, word in enumerate(words):
                    if not isinstance(word, dict):
                        continue
                    decoded = word.get("decoded")
                    if not isinstance(decoded, dict):
                        decoded = {}
                    kind = decoded.get("kind")
                    location = {
                        "segment_index": segment_index,
                        "page_index": word.get("page_index", chain.get("page_index")),
                        "page_offset": word.get("page_offset"),
                        "file_offset": word.get("file_offset"),
                    }
                    entry: dict[str, Any] = {
                        "command_index": command_index,
                        "chain_index": current_chain_index,
                        "word_index": word_index,
                        "pointer_format": pointer_format,
                        "raw_word": word.get("raw_word"),
                        "location": location,
                        "kind": kind,
                        "status": "unsupported_pointer_kind",
                        "applied": False,
                        "application_mode": "metadata_only",
                    }

                    file_offset = word.get("file_offset")
                    if isinstance(file_offset, int) and not isinstance(file_offset, bool):
                        if file_offset in seen_locations:
                            entry["status"] = "duplicate_chain_location"
                            unsupported_count += 1
                            entries.append(entry)
                            continue
                        seen_locations.add(file_offset)

                    if kind == "rebase":
                        entry["status"] = "rebase_metadata_only"
                        entry["rebase"] = dict(decoded)
                        rebase_count += 1
                    elif kind == "bind":
                        bind_count += 1
                        import_index = decoded.get("ordinal")
                        entry["import_index"] = import_index
                        entry["pointer_addend"] = decoded.get("addend")
                        entry["pointer_authenticated"] = decoded.get("authenticated", False)
                        if entry["pointer_authenticated"] is True:
                            entry["pointer_authentication"] = {
                                key: decoded.get(key)
                                for key in ("diversity", "address_diversity", "key")
                            }
                        entry["import_addend"] = None
                        entry["addend_handling"] = "preserved_separately_not_applied"

                        if isinstance(import_index, bool) or not isinstance(import_index, int) or import_index < 0:
                            entry["status"] = "pointer_import_ordinal_invalid"
                        else:
                            matching_imports = imports_by_index.get(import_index, [])
                            if not matching_imports:
                                entry["status"] = "pointer_import_ordinal_out_of_range"
                            elif len(matching_imports) > 1:
                                entry["status"] = "import_table_index_ambiguous"
                            else:
                                imported = matching_imports[0]
                                entry["import"] = dict(imported)
                                entry["import_addend"] = imported.get("addend")
                                resolution_matches = resolutions_by_key.get((command_index, import_index), [])
                                if not resolution_matches:
                                    entry["status"] = "symbol_resolution_unavailable"
                                elif len(resolution_matches) > 1:
                                    entry["status"] = "symbol_resolution_ambiguous"
                                else:
                                    resolution = resolution_matches[0]
                                    entry["symbol_resolution"] = dict(resolution)
                                    entry["symbol_metadata_available"] = (
                                        resolution.get("status") == "resolved_export_metadata"
                                    )
                                    entry["status"] = (
                                        "symbol_metadata_available"
                                        if entry["symbol_metadata_available"]
                                        else resolution.get("status", "symbol_unresolved")
                                    )
                    else:
                        unsupported_count += 1
                    entries.append(entry)

    return {
        "version": 1,
        "mode": "metadata_only",
        "applied": False,
        "command_count": sum(
            1 for command in image.commands
            if isinstance(command.details.get("chained_fixups"), dict)
        ),
        "segment_count": len(segments),
        "entry_count": len(entries),
        "bind_count": bind_count,
        "rebase_count": rebase_count,
        "unsupported_count": unsupported_count,
        "segments": segments,
        "entries": entries,
    }
