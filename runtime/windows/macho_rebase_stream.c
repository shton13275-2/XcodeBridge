#include "macho_rebase_stream.h"

#include <string.h>

#define XB_REBASE_OPCODE_DONE UINT8_C(0x00)
#define XB_REBASE_OPCODE_SET_TYPE UINT8_C(0x10)
#define XB_REBASE_OPCODE_SET_SEGMENT_AND_OFFSET UINT8_C(0x20)
#define XB_REBASE_OPCODE_ADD_ADDR_ULEB UINT8_C(0x30)
#define XB_REBASE_OPCODE_ADD_ADDR_IMM_SCALED UINT8_C(0x40)
#define XB_REBASE_OPCODE_DO_IMM_TIMES UINT8_C(0x50)
#define XB_REBASE_OPCODE_DO_ULEB_TIMES UINT8_C(0x60)
#define XB_REBASE_OPCODE_DO_ADD_ADDR_ULEB UINT8_C(0x70)
#define XB_REBASE_OPCODE_DO_ULEB_TIMES_SKIPPING UINT8_C(0x80)
#define XB_REBASE_TYPE_POINTER UINT8_C(1)

static int xb_rebase_read_uleb(
    const uint8_t *bytes, size_t length, size_t *cursor, uint64_t *out_value) {
    uint64_t value = 0u;
    unsigned shift = 0u;
    unsigned count;
    for (count = 0u; count < 10u; ++count) {
        uint8_t byte, payload;
        if (*cursor >= length) return 0;
        byte = bytes[(*cursor)++];
        payload = (uint8_t)(byte & 0x7Fu);
        if (shift == 63u && payload > 1u) return 0;
        value |= ((uint64_t)payload) << shift;
        if ((byte & 0x80u) == 0u) {
            *out_value = value;
            return 1;
        }
        shift += 7u;
    }
    return 0;
}

static int xb_rebase_advance(
    uint64_t *offset, uint64_t amount, uint64_t segment_size) {
    if (amount > UINT64_MAX - *offset) return 0;
    *offset += amount;
    return *offset <= segment_size;
}

static int xb_rebase_emit(
    xb_rebase_intent *intents, size_t capacity, size_t *count,
    uint32_t segment_index, uint64_t segment_offset,
    const xb_rebase_segment_layout *segments, size_t segment_count) {
    size_t i;
    if ((size_t)segment_index >= segment_count ||
        *count >= capacity || *count >= XB_REBASE_MAX_INTENTS)
        return -1;
    if (segment_offset > segments[segment_index].vm_size ||
        XB_REBASE_POINTER_SIZE >
            segments[segment_index].vm_size - segment_offset ||
        segment_offset > segments[segment_index].file_size ||
        XB_REBASE_POINTER_SIZE >
            segments[segment_index].file_size - segment_offset)
        return 0;
    for (i = 0u; i < *count; ++i) {
        const xb_rebase_intent *prior = &intents[i];
        if (prior->segment_index == segment_index &&
            segment_offset < prior->segment_offset + XB_REBASE_POINTER_SIZE &&
            prior->segment_offset < segment_offset + XB_REBASE_POINTER_SIZE)
            return 0;
    }
    intents[*count].segment_index = segment_index;
    intents[*count].segment_offset = segment_offset;
    ++(*count);
    return 1;
}

xb_rebase_status xb_macho_parse_classic_rebase_stream(
    const uint8_t *stream_bytes, size_t stream_size,
    const xb_rebase_segment_layout *segments, size_t segment_count,
    xb_rebase_intent *intents, size_t intent_capacity,
    size_t *out_intent_count) {
    xb_rebase_intent staged[XB_REBASE_MAX_INTENTS];
    size_t cursor = 0u, count = 0u;
    uint64_t segment_offset = 0u;
    uint32_t segment_index = 0u;
    int has_type = 0, has_segment = 0, done = 0;

    if (out_intent_count == NULL) return XB_REBASE_INVALID_ARGUMENT;
    *out_intent_count = 0u;
    if (stream_bytes == NULL || stream_size == 0u ||
        segments == NULL || segment_count == 0u ||
        segment_count > XB_REBASE_MAX_SEGMENTS ||
        (intent_capacity != 0u && intents == NULL))
        return XB_REBASE_INVALID_ARGUMENT;
    if (stream_size > XB_REBASE_STREAM_LIMIT)
        return XB_REBASE_CAPACITY_EXCEEDED;
    memset(staged, 0, sizeof(staged));

    while (cursor < stream_size && !done) {
        uint8_t byte = stream_bytes[cursor++];
        uint8_t opcode = (uint8_t)(byte & 0xF0u);
        uint8_t immediate = (uint8_t)(byte & 0x0Fu);
        uint64_t value, count64, skip;
        uint64_t i;
        int emitted;

        switch (opcode) {
        case XB_REBASE_OPCODE_DONE:
            if (byte != XB_REBASE_OPCODE_DONE || cursor != stream_size ||
                count == 0u)
                return XB_REBASE_MALFORMED;
            done = 1;
            break;
        case XB_REBASE_OPCODE_SET_TYPE:
            if (immediate != XB_REBASE_TYPE_POINTER)
                return XB_REBASE_UNSUPPORTED;
            has_type = 1;
            break;
        case XB_REBASE_OPCODE_SET_SEGMENT_AND_OFFSET:
            if (!has_type || (size_t)immediate >= segment_count ||
                !xb_rebase_read_uleb(stream_bytes, stream_size, &cursor,
                                     &value) ||
                value > segments[immediate].vm_size)
                return XB_REBASE_MALFORMED;
            segment_index = immediate;
            segment_offset = value;
            has_segment = 1;
            break;
        case XB_REBASE_OPCODE_ADD_ADDR_ULEB:
            if (!has_segment ||
                !xb_rebase_read_uleb(stream_bytes, stream_size, &cursor,
                                     &value) ||
                !xb_rebase_advance(&segment_offset, value,
                    segments[segment_index].vm_size))
                return XB_REBASE_MALFORMED;
            break;
        case XB_REBASE_OPCODE_ADD_ADDR_IMM_SCALED:
            if (!has_segment)
                return XB_REBASE_MALFORMED;
            value = (uint64_t)immediate * XB_REBASE_POINTER_SIZE;
            if (!xb_rebase_advance(&segment_offset, value,
                    segments[segment_index].vm_size))
                return XB_REBASE_MALFORMED;
            break;
        case XB_REBASE_OPCODE_DO_IMM_TIMES:
            if (!has_type || !has_segment || immediate == 0u)
                return XB_REBASE_MALFORMED;
            for (i = 0u; i < (uint64_t)immediate; ++i) {
                emitted = xb_rebase_emit(staged, XB_REBASE_MAX_INTENTS,
                    &count, segment_index, segment_offset, segments,
                    segment_count);
                if (emitted < 0) return XB_REBASE_CAPACITY_EXCEEDED;
                if (emitted == 0 ||
                    !xb_rebase_advance(&segment_offset,
                        XB_REBASE_POINTER_SIZE,
                        segments[segment_index].vm_size))
                    return XB_REBASE_MALFORMED;
            }
            break;
        case XB_REBASE_OPCODE_DO_ULEB_TIMES:
            if (!has_type || !has_segment ||
                !xb_rebase_read_uleb(stream_bytes, stream_size, &cursor,
                                     &count64) || count64 == 0u ||
                count64 > XB_REBASE_MAX_INTENTS)
                return XB_REBASE_MALFORMED;
            for (i = 0u; i < count64; ++i) {
                emitted = xb_rebase_emit(staged, XB_REBASE_MAX_INTENTS,
                    &count, segment_index, segment_offset, segments,
                    segment_count);
                if (emitted < 0) return XB_REBASE_CAPACITY_EXCEEDED;
                if (emitted == 0 ||
                    !xb_rebase_advance(&segment_offset,
                        XB_REBASE_POINTER_SIZE,
                        segments[segment_index].vm_size))
                    return XB_REBASE_MALFORMED;
            }
            break;
        case XB_REBASE_OPCODE_DO_ADD_ADDR_ULEB:
            if (!has_type || !has_segment ||
                !xb_rebase_read_uleb(stream_bytes, stream_size, &cursor,
                                     &skip))
                return XB_REBASE_MALFORMED;
            emitted = xb_rebase_emit(staged, XB_REBASE_MAX_INTENTS,
                &count, segment_index, segment_offset, segments,
                segment_count);
            if (emitted < 0) return XB_REBASE_CAPACITY_EXCEEDED;
            if (emitted == 0 ||
                skip > UINT64_MAX - XB_REBASE_POINTER_SIZE ||
                !xb_rebase_advance(&segment_offset,
                    XB_REBASE_POINTER_SIZE + skip,
                    segments[segment_index].vm_size))
                return XB_REBASE_MALFORMED;
            break;
        case XB_REBASE_OPCODE_DO_ULEB_TIMES_SKIPPING:
            if (!has_type || !has_segment ||
                !xb_rebase_read_uleb(stream_bytes, stream_size, &cursor,
                                     &count64) || count64 == 0u ||
                count64 > XB_REBASE_MAX_INTENTS ||
                !xb_rebase_read_uleb(stream_bytes, stream_size, &cursor,
                                     &skip) ||
                skip > UINT64_MAX - XB_REBASE_POINTER_SIZE)
                return XB_REBASE_MALFORMED;
            for (i = 0u; i < count64; ++i) {
                emitted = xb_rebase_emit(staged, XB_REBASE_MAX_INTENTS,
                    &count, segment_index, segment_offset, segments,
                    segment_count);
                if (emitted < 0) return XB_REBASE_CAPACITY_EXCEEDED;
                if (emitted == 0 ||
                    !xb_rebase_advance(&segment_offset,
                        XB_REBASE_POINTER_SIZE + skip,
                        segments[segment_index].vm_size))
                    return XB_REBASE_MALFORMED;
            }
            break;
        default:
            return XB_REBASE_UNSUPPORTED;
        }
    }
    if (!done) return XB_REBASE_MALFORMED;
    if (count > intent_capacity) return XB_REBASE_CAPACITY_EXCEEDED;
    if (count != 0u) memcpy(intents, staged, count * sizeof(staged[0]));
    *out_intent_count = count;
    return XB_REBASE_OK;
}

const char *xb_rebase_status_name(xb_rebase_status status) {
    switch (status) {
    case XB_REBASE_OK: return "ok";
    case XB_REBASE_INVALID_ARGUMENT: return "invalid_argument";
    case XB_REBASE_MALFORMED: return "malformed";
    case XB_REBASE_UNSUPPORTED: return "unsupported";
    case XB_REBASE_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
