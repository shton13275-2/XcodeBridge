#include "macho_fixture_symbol_resolver.h"

#include <string.h>

static size_t xb_bounded_name_length(const char *name) {
    size_t i;
    for (i = 0; i < XB_SYMBOL_NAME_CAPACITY; ++i) {
        if (name[i] == '\0') return i;
    }
    return XB_SYMBOL_NAME_CAPACITY;
}

static int xb_valid_name(const char *name) {
    size_t length = xb_bounded_name_length(name);
    return length > 0u && length < XB_SYMBOL_NAME_CAPACITY;
}

xb_symbol_resolver_status xb_resolve_fixture_symbols(
    const xb_symbol_export *exports, size_t export_count,
    const xb_symbol_request *requests, size_t request_count,
    uint64_t *resolved_addresses, size_t resolved_capacity,
    size_t *resolved_count) {
    uint64_t temporary[XB_SYMBOL_MAX_ENTRIES];
    size_t i, j;

    if (resolved_count == NULL) return XB_SYMBOL_RESOLVER_INVALID_ARGUMENT;
    *resolved_count = 0;
    if ((export_count != 0u && exports == NULL) ||
        (request_count != 0u && requests == NULL) ||
        (request_count != 0u && resolved_addresses == NULL))
        return XB_SYMBOL_RESOLVER_INVALID_ARGUMENT;
    if (export_count > XB_SYMBOL_MAX_ENTRIES ||
        request_count > XB_SYMBOL_MAX_ENTRIES ||
        resolved_capacity < request_count)
        return XB_SYMBOL_RESOLVER_CAPACITY_EXCEEDED;

    for (i = 0; i < export_count; ++i) {
        if (!xb_valid_name(exports[i].symbol) ||
            exports[i].dylib_ordinal == 0u || exports[i].address == 0u)
            return XB_SYMBOL_RESOLVER_MALFORMED;
        for (j = 0; j < i; ++j) {
            if (exports[i].dylib_ordinal == exports[j].dylib_ordinal &&
                strcmp(exports[i].symbol, exports[j].symbol) == 0)
                return XB_SYMBOL_RESOLVER_DUPLICATE_EXPORT;
        }
    }

    for (i = 0; i < request_count; ++i) {
        int found = 0;
        if (!xb_valid_name(requests[i].symbol) ||
            requests[i].dylib_ordinal == 0u ||
            requests[i].weak_import > 1u)
            return XB_SYMBOL_RESOLVER_MALFORMED;
        temporary[i] = 0u;
        for (j = 0; j < export_count; ++j) {
            if (requests[i].dylib_ordinal == exports[j].dylib_ordinal &&
                strcmp(requests[i].symbol, exports[j].symbol) == 0) {
                temporary[i] = exports[j].address;
                found = 1;
                break;
            }
        }
        if (!found && requests[i].weak_import == 0u)
            return XB_SYMBOL_RESOLVER_UNRESOLVED;
    }

    if (request_count != 0u)
        memcpy(resolved_addresses, temporary,
               request_count * sizeof(temporary[0]));
    *resolved_count = request_count;
    return XB_SYMBOL_RESOLVER_OK;
}

const char *xb_symbol_resolver_status_name(xb_symbol_resolver_status status) {
    switch (status) {
    case XB_SYMBOL_RESOLVER_OK: return "ok";
    case XB_SYMBOL_RESOLVER_INVALID_ARGUMENT: return "invalid_argument";
    case XB_SYMBOL_RESOLVER_MALFORMED: return "malformed";
    case XB_SYMBOL_RESOLVER_DUPLICATE_EXPORT: return "duplicate_export";
    case XB_SYMBOL_RESOLVER_UNRESOLVED: return "unresolved";
    case XB_SYMBOL_RESOLVER_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
