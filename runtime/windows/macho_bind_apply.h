#ifndef XCODEBRIDGE_MACHO_BIND_APPLY_H
#define XCODEBRIDGE_MACHO_BIND_APPLY_H

#include <stddef.h>
#include <stdint.h>

#include "macho_bind_stream.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB_BIND_APPLY_MAX_SEGMENTS 32u
#define XB_BIND_APPLY_MAX_INTENTS 65536u

typedef struct xb_bind_segment {
    uint64_t image_offset;
    uint64_t size;
} xb_bind_segment;

typedef struct xb_bind_resolved_intent {
    uint32_t segment_index;
    uint64_t segment_offset;
    int64_t addend;
} xb_bind_resolved_intent;

typedef enum xb_bind_apply_status {
    XB_BIND_APPLY_OK = 0,
    XB_BIND_APPLY_INVALID_ARGUMENT,
    XB_BIND_APPLY_MALFORMED,
    XB_BIND_APPLY_UNSUPPORTED,
    XB_BIND_APPLY_CAPACITY_EXCEEDED,
    XB_BIND_APPLY_ADDRESS_OVERFLOW,
    XB_BIND_APPLY_OVERLAPPING_DESTINATIONS
} xb_bind_apply_status;

/*
 * Applies a fully validated batch of 64-bit little-endian pointer binds.
 * resolved_addresses[i] corresponds to intents[i].
 *
 * Every destination and final address is validated and staged before the
 * first image byte is modified. Any failure leaves image unchanged.
 * This low-level helper does not resolve symbols, map images, load dylibs,
 * or execute code. Callers must supply trusted, already-bounded segment
 * descriptors and resolved addresses.
 */
/*
 * Validate a batch of already-resolved chained-bind destinations and values.
 * This performs no writes. It is called before the caller changes protections.
 */
xb_bind_apply_status xb_macho_validate_resolved_bind_batch(
    size_t image_size,
    const xb_bind_segment *segments,
    size_t segment_count,
    const xb_bind_resolved_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count);

/*
 * Apply an already-resolved batch. Every destination and final address is
 * staged and checked before the first pointer write.
 */
xb_bind_apply_status xb_macho_apply_resolved_bind_batch(
    uint8_t *image,
    size_t image_size,
    const xb_bind_segment *segments,
    size_t segment_count,
    const xb_bind_resolved_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count);

xb_bind_apply_status xb_macho_apply_bind_batch(
    uint8_t *image,
    size_t image_size,
    const xb_bind_segment *segments,
    size_t segment_count,
    const xb_bind_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count);

const char *xb_bind_apply_status_name(xb_bind_apply_status status);

#ifdef __cplusplus
}
#endif

#endif
