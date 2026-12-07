#include "macho_fixture_symbol_resolver.h"

#include <stdio.h>
#include <string.h>

static int check_status(const char *label,
                        const xb_symbol_export *exports, size_t export_count,
                        const xb_symbol_request *requests, size_t request_count,
                        size_t capacity, xb_symbol_resolver_status expected,
                        size_t expected_count) {
    uint64_t addresses[XB_SYMBOL_MAX_ENTRIES];
    size_t count = 77u;
    xb_symbol_resolver_status status;
    size_t i;
    for (i = 0; i < XB_SYMBOL_MAX_ENTRIES; ++i) addresses[i] = UINT64_MAX;
    status = xb_resolve_fixture_symbols(exports, export_count, requests,
                                        request_count, addresses, capacity,
                                        &count);
    if (status != expected || count != expected_count) {
        fprintf(stderr, "%s: got %s count=%zu expected %s count=%zu\n",
                label, xb_symbol_resolver_status_name(status), count,
                xb_symbol_resolver_status_name(expected), expected_count);
        return 0;
    }
    return 1;
}

int main(void) {
    xb_symbol_export exports[2];
    xb_symbol_request requests[2];
    uint64_t addresses[2] = { 0u, 0u };
    size_t count = 0u;
    xb_symbol_resolver_status status;
    xb_symbol_export duplicate_exports[2];

    memset(exports, 0, sizeof(exports));
    memcpy(exports[0].symbol, "_fixture_alpha", sizeof("_fixture_alpha"));
    exports[0].dylib_ordinal = 1u;
    exports[0].address = UINT64_C(0x10001000);
    memcpy(exports[1].symbol, "_fixture_beta", sizeof("_fixture_beta"));
    exports[1].dylib_ordinal = 2u;
    exports[1].address = UINT64_C(0x20002000);

    memset(requests, 0, sizeof(requests));
    memcpy(requests[0].symbol, "_fixture_alpha", sizeof("_fixture_alpha"));
    requests[0].dylib_ordinal = 1u;
    memcpy(requests[1].symbol, "_optional_missing", sizeof("_optional_missing"));
    requests[1].dylib_ordinal = 2u;
    requests[1].weak_import = 1u;

    status = xb_resolve_fixture_symbols(exports, 2u, requests, 2u,
                                        addresses, 2u, &count);
    if (status != XB_SYMBOL_RESOLVER_OK || count != 2u ||
        addresses[0] != UINT64_C(0x10001000) || addresses[1] != 0u)
        return 1;

    if (!check_status("missing-strong", exports, 2u, requests, 1u, 2u,
                      XB_SYMBOL_RESOLVER_OK, 1u))
        return 1;
    memcpy(requests[0].symbol, "_not_present", sizeof("_not_present"));
    if (!check_status("missing-strong", exports, 2u, requests, 1u, 2u,
                      XB_SYMBOL_RESOLVER_UNRESOLVED, 0u))
        return 1;
    memcpy(requests[0].symbol, "_fixture_alpha", sizeof("_fixture_alpha"));
    requests[0].dylib_ordinal = 2u;
    if (!check_status("ordinal-isolation", exports, 2u, requests, 1u, 2u,
                      XB_SYMBOL_RESOLVER_UNRESOLVED, 0u))
        return 1;

    duplicate_exports[0] = exports[0];
    duplicate_exports[1] = exports[0];
    if (!check_status("duplicate-export", duplicate_exports, 2u,
                      requests, 0u, 0u,
                      XB_SYMBOL_RESOLVER_DUPLICATE_EXPORT, 0u))
        return 1;
    if (!check_status("capacity", exports, 2u, requests, 1u, 0u,
                      XB_SYMBOL_RESOLVER_CAPACITY_EXCEEDED, 0u))
        return 1;

    puts("XB9_20_FIXTURE_SYMBOL_RESOLVER_OK");
    return 0;
}
