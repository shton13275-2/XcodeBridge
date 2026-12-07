#ifndef XCODEBRIDGE_MACHO_REBASE_STREAM_H
#define XCODEBRIDGE_MACHO_REBASE_STREAM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_REBASE_MAX_INTENTS 256u
#define XB_REBASE_MAX_SEGMENTS 16u
#define XB_REBASE_POINTER_SIZE 8u
#define XB_REBASE_STREAM_LIMIT (1024u * 1024u)

typedef struct xb_rebase_segment_layout {
    uint64_t vm_size;
    uint64_t file_size;
} xb_rebase_segment_layout;

typedef struct xb_rebase_intent {
    uint32_t segment_index;
    uint64_t segment_offset;
} xb_rebase_intent;

typedef enum xb_rebase_status {
    XB_REBASE_OK = 0,
    XB_REBASE_INVALID_ARGUMENT,
    XB_REBASE_MALFORMED,
    XB_REBASE_UNSUPPORTED,
    XB_REBASE_CAPACITY_EXCEEDED
} xb_rebase_status;

/*
 * Parse a bounded classic dyld rebase stream for 64-bit pointer rebases.
 * Supported opcodes: DONE, SET_TYPE(pointer), SET_SEGMENT_AND_OFFSET_ULEB,
 * ADD_ADDR_ULEB, ADD_ADDR_IMM_SCALED, DO_REBASE_IMM_TIMES,
 * DO_REBASE_ULEB_TIMES, DO_REBASE_ADD_ADDR_ULEB, and
 * DO_REBASE_ULEB_TIMES_SKIPPING_ULEB. Every emitted pointer must fit both
 * its segment's VM and file ranges; overlapping destinations are rejected.
 * The output count is zero on failure.
 */
xb_rebase_status xb_macho_parse_classic_rebase_stream(
    const uint8_t *stream_bytes,
    size_t stream_size,
    const xb_rebase_segment_layout *segments,
    size_t segment_count,
    xb_rebase_intent *intents,
    size_t intent_capacity,
    size_t *out_intent_count);

const char *xb_rebase_status_name(xb_rebase_status status);

#ifdef __cplusplus
}
#endif

#endif
