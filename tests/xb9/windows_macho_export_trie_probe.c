#include "macho_export_trie.h"

#include <stdio.h>
#include <string.h>

static int expect(
    const char *label,
    const uint8_t *bytes,
    size_t size,
    const char *name,
    xb_export_trie_status expected,
    uint64_t expected_offset) {
    uint64_t offset = UINT64_MAX;
    xb_export_trie_status status = xb_macho_export_trie_lookup(
        bytes, size, name, &offset);
    if (status != expected ||
        (status == XB_EXPORT_TRIE_OK && offset != expected_offset) ||
        (status != XB_EXPORT_TRIE_OK && offset != 0u)) {
        fprintf(stderr, "%s: %s offset=%llu expected=%s\n",
                label, xb_export_trie_status_name(status),
                (unsigned long long)offset,
                xb_export_trie_status_name(expected));
        return 0;
    }
    return 1;
}

int main(void) {
    static const uint8_t valid[] = {
        0x00u, 0x01u, '_','f','o','o',0x00u, 0x08u,
        0x03u, 0x00u, 0xB4u, 0x24u, 0x00u
    };
    static const uint8_t missing[] = {
        0x00u, 0x01u, '_','f','o','o',0x00u, 0x08u,
        0x03u, 0x00u, 0xB4u, 0x24u, 0x00u
    };
    static const uint8_t reexport[] = {
        0x00u, 0x01u, '_','f','o','o',0x00u, 0x08u,
        0x03u, 0x08u, 0x01u, 0x00u, 0x00u
    };
    static const uint8_t cycle[] = {
        0x00u, 0x01u, '_','f',0x00u, 0x00u
    };
    static const uint8_t truncated_child[] = {
        0x00u, 0x01u, '_','f','o','o',0x00u, 0x80u
    };
    int ok = 1;

    ok &= expect("valid", valid, sizeof(valid), "_foo",
                 XB_EXPORT_TRIE_OK, UINT64_C(0x1234));
    ok &= expect("not-found", missing, sizeof(missing), "_bar",
                 XB_EXPORT_TRIE_NOT_FOUND, 0u);
    ok &= expect("reexport", reexport, sizeof(reexport), "_foo",
                 XB_EXPORT_TRIE_UNSUPPORTED, 0u);
    ok &= expect("cycle", cycle, sizeof(cycle), "_foo",
                 XB_EXPORT_TRIE_MALFORMED, 0u);
    ok &= expect("truncated-child", truncated_child,
                 sizeof(truncated_child), "_foo",
                 XB_EXPORT_TRIE_MALFORMED, 0u);
    if (!ok) return 1;
    puts("XB9_65_EXPORT_TRIE_PARSER_OK");
    return 0;
}
