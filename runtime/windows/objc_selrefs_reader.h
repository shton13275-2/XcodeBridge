#ifndef XB9_OBJC_SELREFS_READER_H
#define XB9_OBJC_SELREFS_READER_H

#include "objc_metadata_reader.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_OBJC_METADATA_MAX_SELREFS 16384u

typedef struct xb9_objc_metadata_selref {
    uint64_t slot_vm_address;
    uint64_t selector_vm_address;
    char selector[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_metadata_selref;

/*
 * Enumerate every pointer-sized entry in every __objc_selrefs section of a
 * bounded x86_64 MH_EXECUTE, MH_DYLIB, or MH_BUNDLE slice. Direct preferred-VM
 * pointers and the supported DYLD_CHAINED_PTR_64_OFFSET (format 6) REBASE
 * subset are decoded. A chained BIND at a selector-reference slot is
 * unsupported because this reader does not resolve external selector
 * strings. Each target string must resolve to file-backed bytes in this
 * image. No source bytes are changed.
 *
 * Records are staged and copied only after the complete inventory validates.
 * On failure, out_count is zero and caller records remain unchanged.
 */
xb9_objc_metadata_status xb9_objc_metadata_inspect_selrefs_macho(
    const uint8_t *slice_bytes, size_t slice_size,
    xb9_objc_metadata_selref *out_selrefs,
    size_t selref_capacity, size_t *out_count);

#ifdef __cplusplus
}
#endif
#endif
