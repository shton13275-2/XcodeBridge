#ifndef XCODEBRIDGE_MACHO_EXPORT_TRIE_H
#define XCODEBRIDGE_MACHO_EXPORT_TRIE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_EXPORT_TRIE_MAX_BYTES (4u * 1024u * 1024u)
#define XB_EXPORT_TRIE_NAME_CAPACITY 256u

typedef enum xb_export_trie_status {
    XB_EXPORT_TRIE_OK = 0,
    XB_EXPORT_TRIE_INVALID_ARGUMENT,
    XB_EXPORT_TRIE_MALFORMED,
    XB_EXPORT_TRIE_UNSUPPORTED,
    XB_EXPORT_TRIE_NOT_FOUND,
    XB_EXPORT_TRIE_CAPACITY_EXCEEDED
} xb_export_trie_status;

/*
 * Resolve one exact name from a bounded dyld export trie.
 *
 * Supports regular, non-absolute exports with no terminal flags. The returned
 * address is the export's image-relative offset from the Mach-O preferred
 * image base. Re-exports, absolute exports, weak exports, stub/resolver
 * terminals, malformed nodes, and cyclic paths are rejected.
 */
xb_export_trie_status xb_macho_export_trie_lookup(
    const uint8_t *trie_bytes,
    size_t trie_size,
    const char *symbol_name,
    uint64_t *out_image_offset);

const char *xb_export_trie_status_name(xb_export_trie_status status);

#ifdef __cplusplus
}
#endif

#endif
