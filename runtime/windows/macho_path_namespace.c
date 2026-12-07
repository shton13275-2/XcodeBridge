#include "macho_path_namespace.h"

#include <string.h>

static size_t xb_namespace_length(const char *value, size_t limit) {
    size_t length = 0u;
    if (value == NULL) return limit;
    while (length < limit && value[length] != '\0') ++length;
    return length;
}

static int xb_namespace_valid_host_root(const char *path, size_t length) {
    if (length >= 3u &&
        ((path[0] >= 'A' && path[0] <= 'Z') ||
         (path[0] >= 'a' && path[0] <= 'z')) &&
        path[1] == ':' && (path[2] == '\\' || path[2] == '/'))
        return 1;
    if (length >= 5u && path[0] == '\\' && path[1] == '\\')
        return 1;
    return 0;
}

static int xb_namespace_valid_macho_prefix(const char *path, size_t length) {
    size_t i;
    if (length == 0u || path[0] != '/' ||
        (length > 1u && path[1] == '/')) return 0;
    for (i = 0u; i < length; ++i) {
        if (path[i] == '\\') return 0;
    }
    return 1;
}

static int xb_namespace_has_traversal(const char *path, size_t length) {
    size_t start = 0u, i;
    for (i = 0u; i <= length; ++i) {
        if (i == length || path[i] == '/') {
            size_t segment_length = i - start;
            if ((segment_length == 1u && path[start] == '.') ||
                (segment_length == 2u && path[start] == '.' &&
                 path[start + 1u] == '.'))
                return 1;
            start = i + 1u;
        }
    }
    return 0;
}

static int xb_namespace_prefix_matches(const char *path,
                                       size_t path_length,
                                       const char *prefix,
                                       size_t prefix_length) {
    if (prefix_length > path_length ||
        memcmp(path, prefix, prefix_length) != 0)
        return 0;
    if (prefix_length == 1u && prefix[0] == '/') return 1;
    return path_length == prefix_length || path[prefix_length] == '/';
}

xb_macho_namespace_status xb_macho_translate_path(
    const char *macho_path,
    const xb_macho_path_mapping *mappings,
    size_t mapping_count,
    char *host_path,
    size_t host_path_capacity) {
    size_t path_length, best_index = XB_MACHO_NAMESPACE_MAX_MAPPINGS;
    size_t best_prefix_length = 0u, i, host_length, suffix_length;
    char staged[XB_MACHO_NAMESPACE_PATH_CAPACITY];

    if (macho_path == NULL || mappings == NULL || host_path == NULL ||
        host_path_capacity == 0u)
        return XB_MACHO_NAMESPACE_INVALID_ARGUMENT;
    if (mapping_count == 0u)
        return XB_MACHO_NAMESPACE_UNMAPPED_PATH;
    if (mapping_count > XB_MACHO_NAMESPACE_MAX_MAPPINGS)
        return XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED;

    path_length = xb_namespace_length(macho_path,
                                      XB_MACHO_NAMESPACE_PATH_CAPACITY);
    if (path_length == 0u ||
        path_length >= XB_MACHO_NAMESPACE_PATH_CAPACITY ||
        !xb_namespace_valid_macho_prefix(macho_path, path_length))
        return XB_MACHO_NAMESPACE_MALFORMED_MAPPING;
    if (xb_namespace_has_traversal(macho_path, path_length))
        return XB_MACHO_NAMESPACE_PATH_TRAVERSAL;

    for (i = 0u; i < mapping_count; ++i) {
        size_t source_length = xb_namespace_length(
            mappings[i].macho_prefix, XB_MACHO_NAMESPACE_PATH_CAPACITY);
        size_t destination_length = xb_namespace_length(
            mappings[i].host_prefix, XB_MACHO_NAMESPACE_PATH_CAPACITY);
        if (source_length == 0u ||
            source_length >= XB_MACHO_NAMESPACE_PATH_CAPACITY ||
            destination_length == 0u ||
            destination_length >= XB_MACHO_NAMESPACE_PATH_CAPACITY ||
            !xb_namespace_valid_macho_prefix(mappings[i].macho_prefix,
                                             source_length) ||
            !xb_namespace_valid_host_root(mappings[i].host_prefix,
                                          destination_length))
            return XB_MACHO_NAMESPACE_MALFORMED_MAPPING;
        if (xb_namespace_has_traversal(mappings[i].macho_prefix,
                                       source_length))
            return XB_MACHO_NAMESPACE_MALFORMED_MAPPING;
        if (xb_namespace_prefix_matches(macho_path, path_length,
                                        mappings[i].macho_prefix,
                                        source_length) &&
            source_length > best_prefix_length) {
            best_index = i;
            best_prefix_length = source_length;
        }
    }

    if (best_index == XB_MACHO_NAMESPACE_MAX_MAPPINGS)
        return XB_MACHO_NAMESPACE_UNMAPPED_PATH;

    host_length = xb_namespace_length(mappings[best_index].host_prefix,
                                      XB_MACHO_NAMESPACE_PATH_CAPACITY);
    suffix_length = path_length - best_prefix_length;
    if (host_length + suffix_length + 1u > sizeof(staged) ||
        host_length + suffix_length + 1u > host_path_capacity)
        return XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED;

    memcpy(staged, mappings[best_index].host_prefix, host_length);
    for (i = 0u; i < suffix_length; ++i) {
        char ch = macho_path[best_prefix_length + i];
        if (ch == '/') ch = '\\';
        staged[host_length + i] = ch;
    }
    staged[host_length + suffix_length] = '\0';
    memcpy(host_path, staged, host_length + suffix_length + 1u);
    return XB_MACHO_NAMESPACE_OK;
}

const char *xb_macho_namespace_status_name(
    xb_macho_namespace_status status) {
    switch (status) {
    case XB_MACHO_NAMESPACE_OK: return "ok";
    case XB_MACHO_NAMESPACE_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_NAMESPACE_MALFORMED_MAPPING: return "malformed_mapping";
    case XB_MACHO_NAMESPACE_UNMAPPED_PATH: return "unmapped_path";
    case XB_MACHO_NAMESPACE_PATH_TRAVERSAL: return "path_traversal";
    case XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
