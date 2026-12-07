#include "macho_bind_apply.h"

#include <stdlib.h>
#include <string.h>

typedef struct xb_staged_write {
    size_t image_offset;
    uint64_t value;
} xb_staged_write;

static int xb_valid_symbol(const char *symbol) {
    size_t i;
    for (i = 0; i < XB_BIND_SYMBOL_CAPACITY; ++i) {
        if (symbol[i] == '\0') return i != 0u;
    }
    return 0;
}

static int xb_add_signed(uint64_t base, int64_t addend, uint64_t *result) {
    if (addend >= 0) {
        uint64_t positive = (uint64_t)addend;
        if (positive > UINT64_MAX - base) return 0;
        *result = base + positive;
    } else {
        uint64_t magnitude = (uint64_t)(-(addend + 1)) + 1u;
        if (magnitude > base) return 0;
        *result = base - magnitude;
    }
    return 1;
}

static void xb_write_le64(uint8_t *destination, uint64_t value) {
    unsigned i;
    for (i = 0; i < 8u; ++i) {
        destination[i] = (uint8_t)(value & UINT64_C(0xFF));
        value >>= 8u;
    }
}

static xb_bind_apply_status xb_stage_resolved_bind_batch(
    size_t image_size,
    const xb_bind_segment *segments,
    size_t segment_count,
    const xb_bind_resolved_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count,
    xb_staged_write **out_staged) {
    xb_staged_write *staged = NULL;
    size_t i, j;

    if (out_staged == NULL) return XB_BIND_APPLY_INVALID_ARGUMENT;
    *out_staged = NULL;
    if (segments == NULL ||
        (intent_count != 0u &&
         (intents == NULL || resolved_addresses == NULL)))
        return XB_BIND_APPLY_INVALID_ARGUMENT;
    if (segment_count == 0u ||
        segment_count > XB_BIND_APPLY_MAX_SEGMENTS ||
        intent_count > XB_BIND_APPLY_MAX_INTENTS ||
        intent_count > SIZE_MAX / sizeof(*staged))
        return XB_BIND_APPLY_CAPACITY_EXCEEDED;

    for (i = 0u; i < segment_count; ++i) {
        if (segments[i].image_offset > (uint64_t)image_size ||
            segments[i].size > (uint64_t)image_size - segments[i].image_offset)
            return XB_BIND_APPLY_MALFORMED;
    }

    if (intent_count != 0u) {
        staged = (xb_staged_write *)malloc(intent_count * sizeof(*staged));
        if (staged == NULL) return XB_BIND_APPLY_CAPACITY_EXCEEDED;
    }

    for (i = 0u; i < intent_count; ++i) {
        const xb_bind_resolved_intent *intent = &intents[i];
        const xb_bind_segment *segment;
        uint64_t absolute, final_address;

        if ((size_t)intent->segment_index >= segment_count) {
            free(staged);
            return XB_BIND_APPLY_MALFORMED;
        }
        segment = &segments[intent->segment_index];
        if (intent->segment_offset > segment->size ||
            XB_BIND_POINTER_SIZE > segment->size - intent->segment_offset ||
            segment->image_offset > UINT64_MAX - intent->segment_offset) {
            free(staged);
            return XB_BIND_APPLY_MALFORMED;
        }
        absolute = segment->image_offset + intent->segment_offset;
        if (absolute > (uint64_t)image_size ||
            XB_BIND_POINTER_SIZE > (uint64_t)image_size - absolute ||
            absolute > (uint64_t)SIZE_MAX) {
            free(staged);
            return XB_BIND_APPLY_MALFORMED;
        }
        if (!xb_add_signed(resolved_addresses[i], intent->addend,
                           &final_address)) {
            free(staged);
            return XB_BIND_APPLY_ADDRESS_OVERFLOW;
        }
        for (j = 0u; j < i; ++j) {
            uint64_t prior = (uint64_t)staged[j].image_offset;
            if (absolute < prior + XB_BIND_POINTER_SIZE &&
                prior < absolute + XB_BIND_POINTER_SIZE) {
                free(staged);
                return XB_BIND_APPLY_OVERLAPPING_DESTINATIONS;
            }
        }
        staged[i].image_offset = (size_t)absolute;
        staged[i].value = final_address;
    }

    *out_staged = staged;
    return XB_BIND_APPLY_OK;
}

xb_bind_apply_status xb_macho_validate_resolved_bind_batch(
    size_t image_size,
    const xb_bind_segment *segments,
    size_t segment_count,
    const xb_bind_resolved_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count) {
    xb_staged_write *staged = NULL;
    xb_bind_apply_status status = xb_stage_resolved_bind_batch(
        image_size, segments, segment_count, intents, resolved_addresses,
        intent_count, &staged);
    free(staged);
    return status;
}

xb_bind_apply_status xb_macho_apply_resolved_bind_batch(
    uint8_t *image,
    size_t image_size,
    const xb_bind_segment *segments,
    size_t segment_count,
    const xb_bind_resolved_intent *intents,
    const uint64_t *resolved_addresses,
    size_t intent_count) {
    xb_staged_write *staged = NULL;
    xb_bind_apply_status status;
    size_t i;

    if (image == NULL) return XB_BIND_APPLY_INVALID_ARGUMENT;
    status = xb_stage_resolved_bind_batch(
        image_size, segments, segment_count, intents, resolved_addresses,
        intent_count, &staged);
    if (status != XB_BIND_APPLY_OK) return status;

    for (i = 0u; i < intent_count; ++i)
        xb_write_le64(image + staged[i].image_offset, staged[i].value);
    free(staged);
    return XB_BIND_APPLY_OK;
}

xb_bind_apply_status xb_macho_apply_bind_batch(
    uint8_t *image, size_t image_size,
    const xb_bind_segment *segments, size_t segment_count,
    const xb_bind_intent *intents, const uint64_t *resolved_addresses,
    size_t intent_count) {
    xb_staged_write staged[XB_BIND_MAX_INTENTS];
    size_t i, j;

    if (image == NULL || segments == NULL ||
        (intent_count != 0u && (intents == NULL || resolved_addresses == NULL)))
        return XB_BIND_APPLY_INVALID_ARGUMENT;
    if (segment_count == 0u || segment_count > XB_BIND_APPLY_MAX_SEGMENTS ||
        intent_count > XB_BIND_MAX_INTENTS)
        return XB_BIND_APPLY_CAPACITY_EXCEEDED;

    for (i = 0; i < segment_count; ++i) {
        if (segments[i].image_offset > (uint64_t)image_size ||
            segments[i].size > (uint64_t)image_size - segments[i].image_offset)
            return XB_BIND_APPLY_MALFORMED;
    }

    for (i = 0; i < intent_count; ++i) {
        const xb_bind_intent *intent = &intents[i];
        const xb_bind_segment *segment;
        uint64_t absolute, final_address;
        if (!xb_valid_symbol(intent->symbol) || intent->dylib_ordinal == 0u)
            return XB_BIND_APPLY_MALFORMED;
        if (intent->bind_type != 1u) return XB_BIND_APPLY_UNSUPPORTED;
        if ((size_t)intent->segment_index >= segment_count)
            return XB_BIND_APPLY_MALFORMED;
        segment = &segments[intent->segment_index];
        if (intent->segment_offset > segment->size ||
            XB_BIND_POINTER_SIZE > segment->size - intent->segment_offset)
            return XB_BIND_APPLY_MALFORMED;
        if (segment->image_offset > UINT64_MAX - intent->segment_offset)
            return XB_BIND_APPLY_MALFORMED;
        absolute = segment->image_offset + intent->segment_offset;
        if (absolute > (uint64_t)image_size ||
            XB_BIND_POINTER_SIZE > (uint64_t)image_size - absolute ||
            absolute > (uint64_t)SIZE_MAX)
            return XB_BIND_APPLY_MALFORMED;
        if (!xb_add_signed(resolved_addresses[i], intent->addend,
                           &final_address))
            return XB_BIND_APPLY_ADDRESS_OVERFLOW;
        for (j = 0; j < i; ++j) {
            uint64_t prior = (uint64_t)staged[j].image_offset;
            if (absolute < prior + XB_BIND_POINTER_SIZE &&
                prior < absolute + XB_BIND_POINTER_SIZE)
                return XB_BIND_APPLY_OVERLAPPING_DESTINATIONS;
        }
        staged[i].image_offset = (size_t)absolute;
        staged[i].value = final_address;
    }

    for (i = 0; i < intent_count; ++i)
        xb_write_le64(image + staged[i].image_offset, staged[i].value);
    return XB_BIND_APPLY_OK;
}

const char *xb_bind_apply_status_name(xb_bind_apply_status status) {
    switch (status) {
    case XB_BIND_APPLY_OK: return "ok";
    case XB_BIND_APPLY_INVALID_ARGUMENT: return "invalid_argument";
    case XB_BIND_APPLY_MALFORMED: return "malformed";
    case XB_BIND_APPLY_UNSUPPORTED: return "unsupported";
    case XB_BIND_APPLY_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB_BIND_APPLY_ADDRESS_OVERFLOW: return "address_overflow";
    case XB_BIND_APPLY_OVERLAPPING_DESTINATIONS: return "overlapping_destinations";
    default: return "unknown";
    }
}
