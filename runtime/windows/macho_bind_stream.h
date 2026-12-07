#ifndef XCODEBRIDGE_MACHO_BIND_STREAM_H
#define XCODEBRIDGE_MACHO_BIND_STREAM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_BIND_MAX_INTENTS 256u
#define XB_BIND_SYMBOL_CAPACITY 256u
#define XB_BIND_POINTER_SIZE 8u

typedef enum xb_bind_status {
    XB_BIND_OK = 0,
    XB_BIND_INVALID_ARGUMENT,
    XB_BIND_MALFORMED,
    XB_BIND_UNSUPPORTED,
    XB_BIND_CAPACITY_EXCEEDED
} xb_bind_status;

typedef struct xb_bind_intent {
    char symbol[XB_BIND_SYMBOL_CAPACITY];
    uint32_t dylib_ordinal;
    uint32_t segment_index;
    uint64_t segment_offset;
    int64_t addend;
    uint8_t bind_type;
} xb_bind_intent;

/*
 * Parses a deliberately small classic dyld bind-stream subset.
 * Supported: ordinal-immediate/ULEB, symbol with zero flags, pointer type,
 * SLEB addend, segment+offset, ADD_ADDR_ULEB, DO_BIND,
 * DO_BIND_ADD_ADDR_ULEB, and DONE.
 *
 * Special ordinals, weak/chained/threaded formats, repeated-bind opcodes,
 * non-pointer bind types, and unknown opcodes are rejected. This routine
 * only emits caller-owned intents: it never resolves symbols or writes memory.
 * Segment sizes and dependency_count come from separately validated metadata.
 * On failure, *intent_count is zero; no partial result is promised.
 */
xb_bind_status xb_macho_parse_classic_bind_stream(
    const uint8_t *stream,
    size_t stream_size,
    size_t dependency_count,
    const uint64_t *segment_sizes,
    size_t segment_count,
    xb_bind_intent *intents,
    size_t intent_capacity,
    size_t *intent_count);

const char *xb_bind_status_name(xb_bind_status status);

#ifdef __cplusplus
}
#endif

#endif
