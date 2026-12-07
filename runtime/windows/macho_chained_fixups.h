#ifndef XCODEBRIDGE_MACHO_CHAINED_FIXUPS_H
#define XCODEBRIDGE_MACHO_CHAINED_FIXUPS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_CHAINED_FIXUPS_MAX_PAYLOAD (4u * 1024u * 1024u)
#define XB_CHAINED_FIXUPS_MAX_IMPORTS 65536u
#define XB_CHAINED_FIXUPS_MAX_POINTERS 65536u
#define XB_CHAINED_FIXUPS_MAX_SYMBOL_NAME 1024u
#define XB_CHAINED_FIXUPS_MAX_SEGMENTS 16u

typedef enum xb_chained_fixups_status {
    XB_CHAINED_FIXUPS_OK = 0,
    XB_CHAINED_FIXUPS_INVALID_ARGUMENT,
    XB_CHAINED_FIXUPS_MALFORMED,
    XB_CHAINED_FIXUPS_UNSUPPORTED,
    XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED
} xb_chained_fixups_status;

typedef struct xb_chained_segment_layout {
    uint64_t vm_address;
    uint64_t vm_size;
    uint64_t file_offset;
    uint64_t file_size;
} xb_chained_segment_layout;

typedef struct xb_chained_fixups_summary {
    uint32_t import_count;
    uint32_t pointer_count;
    uint32_t bind_count;
    uint32_t rebase_count;
    uint32_t segment_count;
} xb_chained_fixups_summary;


typedef enum xb_chained_fixup_kind {
    XB_CHAINED_FIXUP_REBASE = 1,
    XB_CHAINED_FIXUP_BIND = 2
} xb_chained_fixup_kind;

typedef struct xb_chained_fixup_intent {
    uint32_t segment_index;
    uint64_t segment_offset;
    uint64_t target_offset;
    uint64_t symbol_name_file_offset;
    uint32_t import_index;
    uint16_t symbol_name_length;
    int32_t library_ordinal;
    int64_t import_addend;
    int64_t pointer_addend;
    uint8_t kind;
} xb_chained_fixup_intent;

/*
 * Validate a bounded LC_DYLD_CHAINED_FIXUPS payload for an x86_64 image.
 *
 * The supported subset is DYLD_CHAINED_PTR_64_OFFSET (format 6), 4 KiB
 * pages, uncompressed symbols, non-weak imports with self or positive
 * dependency ordinals, and one chain start per page. Multi-start pages,
 * authenticated/ARM64E pointers, other pointer formats, special ordinals,
 * and compressed symbol pools are rejected.
 *
 * Every chain site is checked against the selected segment's file and VM
 * extents. Every bind ordinal and symbol name is checked. Rebase targets must
 * resolve inside a segment of this same image, and the format-6 high8 field
 * must be zero for this narrow native subset. No address is relocated and
 * no memory or file bytes are changed.
 */
xb_chained_fixups_status xb_macho_validate_chained_fixups(
    const uint8_t *file_bytes,
    size_t file_size,
    uint32_t payload_offset,
    uint32_t payload_size,
    const xb_chained_segment_layout *segments,
    size_t segment_count,
    uint64_t preferred_base,
    size_t dependency_count,
    xb_chained_fixups_summary *out_summary);

/*
 * Collect decoded, validated chain words into caller-owned intents.
 * The input is revalidated before any intent is emitted. Callers must ignore
 * the output array unless XB_CHAINED_FIXUPS_OK is returned. Bind intents
 * include the decoded import's library ordinal, bounded symbol-name location,
 * signed import addend, and signed 8-bit inline pointer addend. The name
 * location is an absolute file offset into the immutable input byte buffer.
 */
xb_chained_fixups_status xb_macho_collect_chained_fixups(
    const uint8_t *file_bytes,
    size_t file_size,
    uint32_t payload_offset,
    uint32_t payload_size,
    const xb_chained_segment_layout *segments,
    size_t segment_count,
    uint64_t preferred_base,
    size_t dependency_count,
    xb_chained_fixup_intent *out_intents,
    size_t intent_capacity,
    size_t *out_intent_count,
    xb_chained_fixups_summary *out_summary);

const char *xb_chained_fixups_status_name(xb_chained_fixups_status status);

#ifdef __cplusplus
}
#endif

#endif
