#include "macho_import_bridge.h"

#include <string.h>

static int xb_import_bridge_symbol_is_valid(const char *symbol_name) {
    size_t i;
    if (symbol_name == NULL) return 0;
    for (i = 0u; i < XB_MACHO_IMPORT_BRIDGE_SYMBOL_CAPACITY; ++i) {
        if (symbol_name[i] == '\0') return i != 0u;
    }
    return 0;
}

xb_macho_import_bridge_status xb_macho_validate_import_bridge_registry(
    const xb_macho_import_bridge_registry *registry) {
    size_t i, j;
    if (registry == NULL) return XB_MACHO_IMPORT_BRIDGE_OK;
    if (registry->entry_count > XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES)
        return XB_MACHO_IMPORT_BRIDGE_TOO_MANY_ENTRIES;
    if (registry->entry_count != 0u && registry->entries == NULL)
        return XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT;

    for (i = 0u; i < registry->entry_count; ++i) {
        const xb_macho_import_bridge_entry *entry = &registry->entries[i];
        if (!xb_import_bridge_symbol_is_valid(entry->symbol_name))
            return XB_MACHO_IMPORT_BRIDGE_INVALID_SYMBOL;
        if (entry->bridge_address == 0u)
            return XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT;
        if (entry->guest_abi != XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64 ||
            entry->host_abi != XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64)
            return XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_ABI;
        if (entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_UNARY &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_BINARY &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_RETURN &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_ROUNDTRIP &&
            entry->signature !=
                XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DESCRIPTOR_DRIVEN_SYSV_TO_WIN64)
            return XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_SIGNATURE;

        for (j = 0u; j < i; ++j) {
            if (strcmp(entry->symbol_name,
                       registry->entries[j].symbol_name) == 0)
                return XB_MACHO_IMPORT_BRIDGE_DUPLICATE_SYMBOL;
        }
    }
    return XB_MACHO_IMPORT_BRIDGE_OK;
}

xb_macho_import_bridge_status xb_macho_select_import_bridge(
    const xb_macho_import_bridge_registry *registry,
    const char *symbol_name,
    uint64_t resolved_address,
    uint64_t *out_address,
    xb_macho_import_bridge_signature *out_signature) {
    xb_macho_import_bridge_status status;
    uint64_t selected_address;
    xb_macho_import_bridge_signature selected_signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;
    size_t i;

    if (out_address == NULL || resolved_address == 0u ||
        !xb_import_bridge_symbol_is_valid(symbol_name))
        return XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT;

    status = xb_macho_validate_import_bridge_registry(registry);
    if (status != XB_MACHO_IMPORT_BRIDGE_OK) return status;

    selected_address = resolved_address;
    if (registry != NULL) {
        for (i = 0u; i < registry->entry_count; ++i) {
            const xb_macho_import_bridge_entry *entry = &registry->entries[i];
            if (strcmp(entry->symbol_name, symbol_name) == 0) {
                selected_address = entry->bridge_address;
                selected_signature = entry->signature;
                break;
            }
        }
    }

    *out_address = selected_address;
    if (out_signature != NULL) *out_signature = selected_signature;
    return XB_MACHO_IMPORT_BRIDGE_OK;
}

const char *xb_macho_import_bridge_status_name(
    xb_macho_import_bridge_status status) {
    switch (status) {
    case XB_MACHO_IMPORT_BRIDGE_OK: return "ok";
    case XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_IMPORT_BRIDGE_INVALID_SYMBOL: return "invalid_symbol";
    case XB_MACHO_IMPORT_BRIDGE_TOO_MANY_ENTRIES: return "too_many_entries";
    case XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_ABI: return "unsupported_abi";
    case XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_SIGNATURE:
        return "unsupported_signature";
    case XB_MACHO_IMPORT_BRIDGE_DUPLICATE_SYMBOL: return "duplicate_symbol";
    default: return "unknown";
    }
}
