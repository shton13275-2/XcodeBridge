#ifndef XCODEBRIDGE_MACHO_FIXTURE_SYMBOL_RESOLVER_H
#define XCODEBRIDGE_MACHO_FIXTURE_SYMBOL_RESOLVER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_SYMBOL_MAX_ENTRIES 256u
#define XB_SYMBOL_NAME_CAPACITY 256u

typedef enum xb_symbol_resolver_status {
    XB_SYMBOL_RESOLVER_OK = 0,
    XB_SYMBOL_RESOLVER_INVALID_ARGUMENT,
    XB_SYMBOL_RESOLVER_MALFORMED,
    XB_SYMBOL_RESOLVER_DUPLICATE_EXPORT,
    XB_SYMBOL_RESOLVER_UNRESOLVED,
    XB_SYMBOL_RESOLVER_CAPACITY_EXCEEDED
} xb_symbol_resolver_status;

typedef struct xb_symbol_export {
    char symbol[XB_SYMBOL_NAME_CAPACITY];
    uint32_t dylib_ordinal;
    uint64_t address;
} xb_symbol_export;

typedef struct xb_symbol_request {
    char symbol[XB_SYMBOL_NAME_CAPACITY];
    uint32_t dylib_ordinal;
    uint8_t weak_import;
} xb_symbol_request;

/*
 * Resolves only against the caller-supplied in-memory export table.
 * The key is (dylib ordinal, exact symbol name); duplicate keys are rejected.
 * Missing strong imports fail; missing weak imports resolve to address zero.
 * This function does not inspect the host filesystem, load images, or write
 * guest memory. On failure, *resolved_count is zero and results are not valid.
 */
xb_symbol_resolver_status xb_resolve_fixture_symbols(
    const xb_symbol_export *exports, size_t export_count,
    const xb_symbol_request *requests, size_t request_count,
    uint64_t *resolved_addresses, size_t resolved_capacity,
    size_t *resolved_count);

const char *xb_symbol_resolver_status_name(xb_symbol_resolver_status status);

#ifdef __cplusplus
}
#endif

#endif
