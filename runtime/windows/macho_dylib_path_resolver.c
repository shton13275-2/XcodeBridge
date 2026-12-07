#include "macho_dylib_path_resolver.h"

#include <string.h>

#define XB_DIRECT_RUNPATH_INDEX UINT32_MAX

static size_t xb_bounded_length(const char *value) {
    size_t length = 0u;
    if (value == NULL) return XB_MACHO_PATH_CAPACITY;
    while (length < XB_MACHO_PATH_CAPACITY && value[length] != '\0')
        ++length;
    return length;
}

static int xb_is_separator(char value) {
    return value == '/' || value == '\\';
}

static int xb_is_absolute_path(const char *path) {
    size_t length;
    if (path == NULL) return 0;
    if (path[0] == '/') return 1;
    length = xb_bounded_length(path);
    return length >= 3u &&
           ((path[0] >= 'A' && path[0] <= 'Z') ||
            (path[0] >= 'a' && path[0] <= 'z')) &&
           path[1] == ':' && xb_is_separator(path[2]);
}

static xb_macho_path_status xb_copy_path(const char *source,
                                          char *destination) {
    size_t length = xb_bounded_length(source);
    if (length == 0u || length >= XB_MACHO_PATH_CAPACITY)
        return XB_MACHO_PATH_MALFORMED;
    memcpy(destination, source, length + 1u);
    return XB_MACHO_PATH_OK;
}

static xb_macho_path_status xb_image_directory(const char *image_path,
                                                char *directory) {
    size_t length = xb_bounded_length(image_path);
    size_t slash = length;
    if (length == 0u || length >= XB_MACHO_PATH_CAPACITY)
        return XB_MACHO_PATH_MALFORMED;
    while (slash > 0u && !xb_is_separator(image_path[slash - 1u]))
        --slash;
    if (slash == 0u) return XB_MACHO_PATH_UNSUPPORTED;
    if (slash == 1u) {
        directory[0] = image_path[0];
        directory[1] = '\0';
    } else if (slash == 3u && image_path[1] == ':') {
        memcpy(directory, image_path, slash);
        directory[slash] = '\0';
    } else {
        memcpy(directory, image_path, slash - 1u);
        directory[slash - 1u] = '\0';
    }
    return XB_MACHO_PATH_OK;
}

static xb_macho_path_status xb_join_path(const char *base,
                                         const char *suffix,
                                         char *output) {
    size_t base_length = xb_bounded_length(base);
    size_t suffix_length = xb_bounded_length(suffix);
    size_t separator_count;
    if (base_length == 0u || base_length >= XB_MACHO_PATH_CAPACITY ||
        suffix_length >= XB_MACHO_PATH_CAPACITY)
        return XB_MACHO_PATH_MALFORMED;
    separator_count = xb_is_separator(base[base_length - 1u]) ? 0u : 1u;
    if (base_length + separator_count + suffix_length >=
        XB_MACHO_PATH_CAPACITY)
        return XB_MACHO_PATH_CAPACITY_EXCEEDED;
    memcpy(output, base, base_length);
    if (separator_count != 0u) output[base_length++] = '/';
    memcpy(output + base_length, suffix, suffix_length);
    output[base_length + suffix_length] = '\0';
    return XB_MACHO_PATH_OK;
}

static xb_macho_path_status xb_expand_directory_token(
    const char *path,
    const xb_macho_path_context *context,
    char *expanded) {
    const char *suffix;
    char directory[XB_MACHO_PATH_CAPACITY];
    xb_macho_path_status status;

    if (strncmp(path, "@loader_path/", 13u) == 0) {
        if (context->loader_image_path == NULL)
            return XB_MACHO_PATH_INVALID_ARGUMENT;
        suffix = path + 13u;
        status = xb_image_directory(context->loader_image_path, directory);
        if (status != XB_MACHO_PATH_OK) return status;
        return xb_join_path(directory, suffix, expanded);
    }
    if (strncmp(path, "@executable_path/", 17u) == 0) {
        if (context->executable_path == NULL)
            return XB_MACHO_PATH_INVALID_ARGUMENT;
        suffix = path + 17u;
        status = xb_image_directory(context->executable_path, directory);
        if (status != XB_MACHO_PATH_OK) return status;
        return xb_join_path(directory, suffix, expanded);
    }
    if (path[0] == '@') return XB_MACHO_PATH_UNSUPPORTED;
    if (!xb_is_absolute_path(path)) return XB_MACHO_PATH_UNSUPPORTED;
    return xb_copy_path(path, expanded);
}

xb_macho_path_status xb_macho_resolve_dylib_path_candidates(
    const char *install_name,
    const xb_macho_path_context *context,
    xb_macho_path_candidate *candidates,
    size_t candidate_capacity,
    size_t *candidate_count) {
    xb_macho_path_candidate staged[XB_MACHO_PATH_MAX_CANDIDATES];
    size_t install_length, staged_count = 0u, i;
    xb_macho_path_status status;

    if (candidate_count == NULL) return XB_MACHO_PATH_INVALID_ARGUMENT;
    *candidate_count = 0u;
    if (install_name == NULL || context == NULL || candidates == NULL)
        return XB_MACHO_PATH_INVALID_ARGUMENT;
    install_length = xb_bounded_length(install_name);
    if (install_length == 0u || install_length >= XB_MACHO_PATH_CAPACITY)
        return XB_MACHO_PATH_MALFORMED;

    if (strncmp(install_name, "@rpath/", 7u) == 0) {
        const char *suffix = install_name + 7u;
        if (suffix[0] == '\0') return XB_MACHO_PATH_MALFORMED;
        if (context->runpath_count == 0u) return XB_MACHO_PATH_NO_CANDIDATE;
        if (context->runpaths == NULL ||
            context->runpath_count > XB_MACHO_PATH_MAX_RUNPATHS)
            return XB_MACHO_PATH_INVALID_ARGUMENT;
        for (i = 0u; i < context->runpath_count; ++i) {
            char expanded_base[XB_MACHO_PATH_CAPACITY];
            if (context->runpaths[i] == NULL)
                return XB_MACHO_PATH_MALFORMED;
            status = xb_expand_directory_token(context->runpaths[i],
                                                context, expanded_base);
            if (status != XB_MACHO_PATH_OK) return status;
            status = xb_join_path(expanded_base, suffix, staged[staged_count].path);
            if (status != XB_MACHO_PATH_OK) return status;
            staged[staged_count].runpath_index = (uint32_t)i;
            ++staged_count;
        }
    } else if (strncmp(install_name, "@loader_path/", 13u) == 0 ||
               strncmp(install_name, "@executable_path/", 17u) == 0) {
        status = xb_expand_directory_token(install_name, context,
                                            staged[0].path);
        if (status != XB_MACHO_PATH_OK) return status;
        staged[0].runpath_index = XB_DIRECT_RUNPATH_INDEX;
        staged_count = 1u;
    } else if (install_name[0] == '@') {
        return XB_MACHO_PATH_UNSUPPORTED;
    } else if (xb_is_absolute_path(install_name)) {
        status = xb_copy_path(install_name, staged[0].path);
        if (status != XB_MACHO_PATH_OK) return status;
        staged[0].runpath_index = XB_DIRECT_RUNPATH_INDEX;
        staged_count = 1u;
    } else {
        return XB_MACHO_PATH_UNSUPPORTED;
    }

    if (staged_count > candidate_capacity ||
        staged_count > XB_MACHO_PATH_MAX_CANDIDATES)
        return XB_MACHO_PATH_CAPACITY_EXCEEDED;
    for (i = 0u; i < staged_count; ++i) candidates[i] = staged[i];
    *candidate_count = staged_count;
    return XB_MACHO_PATH_OK;
}


xb_macho_path_status xb_macho_resolve_dylib_path_candidates_from_image(
    const char *install_name,
    const char *loader_image_path,
    const char *executable_path,
    const uint8_t *loader_image_bytes,
    size_t loader_image_size,
    xb_macho_path_candidate *candidates,
    size_t candidate_capacity,
    size_t *candidate_count) {
    char runpaths[XB_MACHO_PATH_MAX_RUNPATHS][XB_DYLIB_METADATA_NAME_CAPACITY];
    const char *runpath_refs[XB_MACHO_PATH_MAX_RUNPATHS];
    xb_macho_path_context context;
    size_t runpath_count = 0u, i;
    xb_dylib_metadata_status metadata_status;

    if (candidate_count == NULL) return XB_MACHO_PATH_INVALID_ARGUMENT;
    *candidate_count = 0u;
    if (install_name == NULL || loader_image_bytes == NULL ||
        candidates == NULL)
        return XB_MACHO_PATH_INVALID_ARGUMENT;
    metadata_status = xb_macho_inspect_rpaths(
        loader_image_bytes, loader_image_size, runpaths,
        XB_MACHO_PATH_MAX_RUNPATHS, &runpath_count);
    if (metadata_status == XB_DYLIB_METADATA_MALFORMED)
        return XB_MACHO_PATH_MALFORMED;
    if (metadata_status == XB_DYLIB_METADATA_CAPACITY_EXCEEDED)
        return XB_MACHO_PATH_CAPACITY_EXCEEDED;
    if (metadata_status != XB_DYLIB_METADATA_OK)
        return XB_MACHO_PATH_INVALID_ARGUMENT;
    for (i = 0u; i < runpath_count; ++i) runpath_refs[i] = runpaths[i];
    context.loader_image_path = loader_image_path;
    context.executable_path = executable_path;
    context.runpaths = runpath_count == 0u ? NULL : runpath_refs;
    context.runpath_count = runpath_count;
    return xb_macho_resolve_dylib_path_candidates(
        install_name, &context, candidates, candidate_capacity,
        candidate_count);
}

const char *xb_macho_path_status_name(xb_macho_path_status status) {
    switch (status) {
    case XB_MACHO_PATH_OK: return "ok";
    case XB_MACHO_PATH_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_PATH_MALFORMED: return "malformed";
    case XB_MACHO_PATH_UNSUPPORTED: return "unsupported";
    case XB_MACHO_PATH_NO_CANDIDATE: return "no_candidate";
    case XB_MACHO_PATH_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
