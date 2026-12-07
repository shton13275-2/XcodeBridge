#include "macho_bind_stream.h"

#include <string.h>

#define XB_OPCODE_MASK 0xF0u
#define XB_IMMEDIATE_MASK 0x0Fu
#define XB_BIND_OPCODE_DONE 0x00u
#define XB_BIND_OPCODE_SET_DYLIB_ORDINAL_IMM 0x10u
#define XB_BIND_OPCODE_SET_DYLIB_ORDINAL_ULEB 0x20u
#define XB_BIND_OPCODE_SET_SYMBOL_TRAILING_FLAGS_IMM 0x40u
#define XB_BIND_OPCODE_SET_TYPE_IMM 0x50u
#define XB_BIND_OPCODE_SET_ADDEND_SLEB 0x60u
#define XB_BIND_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB 0x70u
#define XB_BIND_OPCODE_ADD_ADDR_ULEB 0x80u
#define XB_BIND_OPCODE_DO_BIND 0x90u
#define XB_BIND_OPCODE_DO_BIND_ADD_ADDR_ULEB 0xA0u
#define XB_BIND_TYPE_POINTER 1u

static int xb_read_uleb(const uint8_t *bytes, size_t size, size_t *cursor,
                        uint64_t *value) {
    uint64_t result = 0;
    unsigned shift = 0;
    unsigned count;
    for (count = 0; count < 10u; ++count) {
        uint8_t byte, payload;
        if (*cursor >= size) return 0;
        byte = bytes[(*cursor)++];
        payload = (uint8_t)(byte & 0x7Fu);
        if (shift == 63u && payload > 1u) return 0;
        result |= ((uint64_t)payload) << shift;
        if ((byte & 0x80u) == 0u) {
            *value = result;
            return 1;
        }
        shift += 7u;
    }
    return 0;
}

static int xb_read_sleb(const uint8_t *bytes, size_t size, size_t *cursor,
                        int64_t *value) {
    uint64_t result = 0;
    unsigned shift = 0;
    unsigned count;
    for (count = 0; count < 10u; ++count) {
        uint8_t byte, payload;
        if (*cursor >= size) return 0;
        byte = bytes[(*cursor)++];
        payload = (uint8_t)(byte & 0x7Fu);
        if (shift == 63u && payload != 0u && payload != 0x7Fu) return 0;
        if (shift == 63u) result |= ((uint64_t)(payload & 1u)) << 63u;
        else result |= ((uint64_t)payload) << shift;
        shift += 7u;
        if ((byte & 0x80u) == 0u) {
            if (shift < 64u && (byte & 0x40u) != 0u)
                result |= UINT64_MAX << shift;
            memcpy(value, &result, sizeof(result));
            return 1;
        }
    }
    return 0;
}

static int xb_add_offset(uint64_t *offset, uint64_t amount,
                         uint64_t segment_size) {
    if (amount > UINT64_MAX - *offset) return 0;
    *offset += amount;
    return *offset <= segment_size;
}

static int xb_emit_bind(xb_bind_intent *intents, size_t capacity,
                        size_t *count, const char *symbol,
                        uint32_t ordinal, uint8_t type,
                        uint32_t segment_index, uint64_t segment_offset,
                        int64_t addend, const uint64_t *segment_sizes) {
    xb_bind_intent item;
    if (*count >= capacity || *count >= XB_BIND_MAX_INTENTS) return -1;
    if (segment_index >= UINT32_MAX ||
        segment_offset > segment_sizes[segment_index] ||
        XB_BIND_POINTER_SIZE > segment_sizes[segment_index] - segment_offset)
        return 0;
    memset(&item, 0, sizeof(item));
    memcpy(item.symbol, symbol, strlen(symbol) + 1u);
    item.dylib_ordinal = ordinal;
    item.bind_type = type;
    item.segment_index = segment_index;
    item.segment_offset = segment_offset;
    item.addend = addend;
    intents[(*count)++] = item;
    return 1;
}

xb_bind_status xb_macho_parse_classic_bind_stream(
    const uint8_t *stream, size_t stream_size, size_t dependency_count,
    const uint64_t *segment_sizes, size_t segment_count,
    xb_bind_intent *intents, size_t intent_capacity, size_t *intent_count) {
    size_t cursor = 0, found = 0;
    uint32_t ordinal = 0, segment_index = 0;
    uint64_t segment_offset = 0;
    int64_t addend = 0;
    uint8_t bind_type = 0;
    char symbol[XB_BIND_SYMBOL_CAPACITY];
    int have_ordinal = 0, have_symbol = 0, have_type = 0, have_segment = 0;
    int done = 0;

    if (intent_count == NULL) return XB_BIND_INVALID_ARGUMENT;
    *intent_count = 0;
    if (stream == NULL || stream_size == 0u || segment_sizes == NULL ||
        segment_count == 0u || segment_count > UINT32_MAX ||
        dependency_count > UINT32_MAX ||
        (intent_capacity != 0u && intents == NULL))
        return XB_BIND_INVALID_ARGUMENT;
    memset(symbol, 0, sizeof(symbol));

    while (cursor < stream_size && !done) {
        uint8_t byte = stream[cursor++];
        uint8_t opcode = (uint8_t)(byte & XB_OPCODE_MASK);
        uint8_t immediate = (uint8_t)(byte & XB_IMMEDIATE_MASK);
        uint64_t value;
        switch (opcode) {
        case XB_BIND_OPCODE_DONE:
            if (byte != XB_BIND_OPCODE_DONE || cursor != stream_size)
                return XB_BIND_MALFORMED;
            done = 1;
            break;
        case XB_BIND_OPCODE_SET_DYLIB_ORDINAL_IMM:
            if (immediate == 0u || (size_t)immediate > dependency_count)
                return XB_BIND_UNSUPPORTED;
            ordinal = immediate;
            have_ordinal = 1;
            break;
        case XB_BIND_OPCODE_SET_DYLIB_ORDINAL_ULEB:
            if (!xb_read_uleb(stream, stream_size, &cursor, &value) ||
                value == 0u || value > dependency_count || value > UINT32_MAX)
                return XB_BIND_MALFORMED;
            ordinal = (uint32_t)value;
            have_ordinal = 1;
            break;
        case XB_BIND_OPCODE_SET_SYMBOL_TRAILING_FLAGS_IMM: {
            size_t start = cursor, length;
            if (immediate != 0u) return XB_BIND_UNSUPPORTED;
            while (cursor < stream_size && stream[cursor] != 0u) ++cursor;
            if (cursor >= stream_size) return XB_BIND_MALFORMED;
            length = cursor - start;
            ++cursor;
            if (length == 0u || length >= sizeof(symbol))
                return XB_BIND_MALFORMED;
            memcpy(symbol, stream + start, length);
            symbol[length] = '\0';
            have_symbol = 1;
            break;
        }
        case XB_BIND_OPCODE_SET_TYPE_IMM:
            if (immediate != XB_BIND_TYPE_POINTER) return XB_BIND_UNSUPPORTED;
            bind_type = immediate;
            have_type = 1;
            break;
        case XB_BIND_OPCODE_SET_ADDEND_SLEB:
            if (!xb_read_sleb(stream, stream_size, &cursor, &addend))
                return XB_BIND_MALFORMED;
            break;
        case XB_BIND_OPCODE_SET_SEGMENT_AND_OFFSET_ULEB:
            if ((size_t)immediate >= segment_count ||
                !xb_read_uleb(stream, stream_size, &cursor, &value) ||
                value > segment_sizes[immediate])
                return XB_BIND_MALFORMED;
            segment_index = immediate;
            segment_offset = value;
            have_segment = 1;
            break;
        case XB_BIND_OPCODE_ADD_ADDR_ULEB:
            if (!have_segment ||
                !xb_read_uleb(stream, stream_size, &cursor, &value) ||
                !xb_add_offset(&segment_offset, value,
                               segment_sizes[segment_index]))
                return XB_BIND_MALFORMED;
            break;
        case XB_BIND_OPCODE_DO_BIND:
        case XB_BIND_OPCODE_DO_BIND_ADD_ADDR_ULEB: {
            int emitted;
            uint64_t skip = 0;
            if (!have_ordinal || !have_symbol || !have_type || !have_segment)
                return XB_BIND_MALFORMED;
            if (opcode == XB_BIND_OPCODE_DO_BIND_ADD_ADDR_ULEB &&
                !xb_read_uleb(stream, stream_size, &cursor, &skip))
                return XB_BIND_MALFORMED;
            emitted = xb_emit_bind(intents, intent_capacity, &found, symbol,
                                   ordinal, bind_type, segment_index,
                                   segment_offset, addend, segment_sizes);
            if (emitted < 0) return XB_BIND_CAPACITY_EXCEEDED;
            if (emitted == 0) return XB_BIND_MALFORMED;
            if (!xb_add_offset(&segment_offset,
                               (uint64_t)XB_BIND_POINTER_SIZE + skip,
                               segment_sizes[segment_index]))
                return XB_BIND_MALFORMED;
            break;
        }
        default:
            return XB_BIND_UNSUPPORTED;
        }
    }
    if (!done) return XB_BIND_MALFORMED;
    *intent_count = found;
    return XB_BIND_OK;
}

const char *xb_bind_status_name(xb_bind_status status) {
    switch (status) {
    case XB_BIND_OK: return "ok";
    case XB_BIND_INVALID_ARGUMENT: return "invalid_argument";
    case XB_BIND_MALFORMED: return "malformed";
    case XB_BIND_UNSUPPORTED: return "unsupported";
    case XB_BIND_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
