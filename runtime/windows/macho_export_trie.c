#include "macho_export_trie.h"

#include <string.h>

static int xb_trie_read_uleb(
    const uint8_t *bytes,
    size_t size,
    size_t *cursor,
    uint64_t *out_value) {
    uint64_t value = 0u;
    unsigned shift = 0u;
    unsigned count;

    for (count = 0u; count < 10u; ++count) {
        uint8_t byte, payload;
        if (*cursor >= size) return 0;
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

static int xb_trie_name_length(const char *name, size_t *length) {
    size_t i;
    if (name == NULL || length == NULL) return 0;
    for (i = 0u; i < XB_EXPORT_TRIE_NAME_CAPACITY; ++i) {
        if (name[i] == '\0') {
            *length = i;
            return i != 0u;
        }
    }
    return 0;
}

xb_export_trie_status xb_macho_export_trie_lookup(
    const uint8_t *trie_bytes,
    size_t trie_size,
    const char *symbol_name,
    uint64_t *out_image_offset) {
    size_t symbol_length = 0u;
    size_t consumed = 0u;
    uint64_t node_offset = 0u;
    uint64_t visited[XB_EXPORT_TRIE_NAME_CAPACITY];
    size_t visited_count = 0u;

    if (out_image_offset == NULL) return XB_EXPORT_TRIE_INVALID_ARGUMENT;
    *out_image_offset = 0u;
    if (trie_bytes == NULL || trie_size == 0u ||
        !xb_trie_name_length(symbol_name, &symbol_length))
        return XB_EXPORT_TRIE_INVALID_ARGUMENT;
    if (trie_size > XB_EXPORT_TRIE_MAX_BYTES)
        return XB_EXPORT_TRIE_CAPACITY_EXCEEDED;

    for (;;) {
        size_t cursor, terminal_end, i;
        uint64_t terminal_size;
        uint8_t child_count;
        uint64_t matched_child = 0u;
        size_t matched_edge_length = 0u;
        int have_match = 0;

        if (node_offset >= (uint64_t)trie_size)
            return XB_EXPORT_TRIE_MALFORMED;
        for (i = 0u; i < visited_count; ++i) {
            if (visited[i] == node_offset)
                return XB_EXPORT_TRIE_MALFORMED;
        }
        if (visited_count >= XB_EXPORT_TRIE_NAME_CAPACITY)
            return XB_EXPORT_TRIE_CAPACITY_EXCEEDED;
        visited[visited_count++] = node_offset;

        cursor = (size_t)node_offset;
        if (!xb_trie_read_uleb(trie_bytes, trie_size, &cursor,
                               &terminal_size) ||
            terminal_size > (uint64_t)(trie_size - cursor))
            return XB_EXPORT_TRIE_MALFORMED;
        terminal_end = cursor + (size_t)terminal_size;

        if (consumed == symbol_length) {
            uint64_t flags, address;
            if (terminal_size == 0u) return XB_EXPORT_TRIE_NOT_FOUND;
            if (!xb_trie_read_uleb(trie_bytes, terminal_end, &cursor,
                                   &flags))
                return XB_EXPORT_TRIE_MALFORMED;
            /* Only ordinary regular exports are currently bindable. */
            if (flags != 0u) return XB_EXPORT_TRIE_UNSUPPORTED;
            if (!xb_trie_read_uleb(trie_bytes, terminal_end, &cursor,
                                   &address) || cursor != terminal_end)
                return XB_EXPORT_TRIE_MALFORMED;
            *out_image_offset = address;
            return XB_EXPORT_TRIE_OK;
        }

        cursor = terminal_end;
        if (cursor >= trie_size) return XB_EXPORT_TRIE_MALFORMED;
        child_count = trie_bytes[cursor++];
        for (i = 0u; i < (size_t)child_count; ++i) {
            size_t edge_start = cursor;
            size_t edge_length;
            uint64_t child_offset;

            while (cursor < trie_size && trie_bytes[cursor] != 0u) {
                if (cursor - edge_start >= XB_EXPORT_TRIE_NAME_CAPACITY)
                    return XB_EXPORT_TRIE_MALFORMED;
                ++cursor;
            }
            if (cursor >= trie_size) return XB_EXPORT_TRIE_MALFORMED;
            edge_length = cursor - edge_start;
            if (edge_length == 0u) return XB_EXPORT_TRIE_MALFORMED;
            ++cursor;
            if (!xb_trie_read_uleb(trie_bytes, trie_size, &cursor,
                                   &child_offset) ||
                child_offset >= (uint64_t)trie_size)
                return XB_EXPORT_TRIE_MALFORMED;

            if (edge_length <= symbol_length - consumed &&
                memcmp(trie_bytes + edge_start,
                       symbol_name + consumed, edge_length) == 0) {
                if (have_match) return XB_EXPORT_TRIE_MALFORMED;
                have_match = 1;
                matched_child = child_offset;
                matched_edge_length = edge_length;
            }
        }
        if (!have_match) return XB_EXPORT_TRIE_NOT_FOUND;
        consumed += matched_edge_length;
        node_offset = matched_child;
    }
}

const char *xb_export_trie_status_name(xb_export_trie_status status) {
    switch (status) {
    case XB_EXPORT_TRIE_OK: return "ok";
    case XB_EXPORT_TRIE_INVALID_ARGUMENT: return "invalid_argument";
    case XB_EXPORT_TRIE_MALFORMED: return "malformed";
    case XB_EXPORT_TRIE_UNSUPPORTED: return "unsupported";
    case XB_EXPORT_TRIE_NOT_FOUND: return "not_found";
    case XB_EXPORT_TRIE_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
