#include "macho_dylib_file_resolver.h"

#include <stdint.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

static int xb_file_candidate_valid(const xb_macho_path_candidate *candidate) {
    size_t i;
    for (i = 0u; i < XB_MACHO_PATH_CAPACITY; ++i) {
        if (candidate->path[i] == '\0') return i != 0u;
    }
    return 0;
}

xb_macho_file_resolver_status xb_macho_select_existing_dylib_candidate(
    const xb_macho_path_candidate *candidates,
    size_t candidate_count,
    xb_macho_file_probe_fn probe,
    void *probe_context,
    xb_macho_path_candidate *selected_candidate,
    size_t *selected_index) {
    size_t i;

    if (selected_index == NULL)
        return XB_MACHO_FILE_RESOLVER_INVALID_ARGUMENT;
    *selected_index = SIZE_MAX;
    if (candidates == NULL || probe == NULL || selected_candidate == NULL)
        return XB_MACHO_FILE_RESOLVER_INVALID_ARGUMENT;
    if (candidate_count == 0u)
        return XB_MACHO_FILE_RESOLVER_NO_CANDIDATE;
    if (candidate_count > XB_MACHO_PATH_MAX_CANDIDATES)
        return XB_MACHO_FILE_RESOLVER_CAPACITY_EXCEEDED;

    for (i = 0u; i < candidate_count; ++i) {
        xb_macho_file_probe_result result;
        if (!xb_file_candidate_valid(&candidates[i]))
            return XB_MACHO_FILE_RESOLVER_MALFORMED_CANDIDATE;
        result = probe(candidates[i].path, probe_context);
        if (result == XB_MACHO_FILE_FOUND) {
            *selected_candidate = candidates[i];
            *selected_index = i;
            return XB_MACHO_FILE_RESOLVER_OK;
        }
        if (result == XB_MACHO_FILE_PROBE_ERROR)
            return XB_MACHO_FILE_RESOLVER_PROBE_FAILED;
        if (result != XB_MACHO_FILE_NOT_FOUND)
            return XB_MACHO_FILE_RESOLVER_PROBE_FAILED;
    }
    return XB_MACHO_FILE_RESOLVER_NOT_FOUND;
}

xb_macho_file_probe_result xb_macho_windows_file_probe(
    const char *candidate_path,
    void *context) {
#ifdef _WIN32
    WCHAR wide_path[XB_MACHO_PATH_CAPACITY];
    DWORD attributes;
    int converted;
    (void)context;
    if (candidate_path == NULL) return XB_MACHO_FILE_PROBE_ERROR;
    converted = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        candidate_path, -1, wide_path, (int)(sizeof(wide_path) / sizeof(wide_path[0])));
    if (converted == 0) return XB_MACHO_FILE_PROBE_ERROR;
    attributes = GetFileAttributesW(wide_path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ||
            error == ERROR_INVALID_NAME)
            return XB_MACHO_FILE_NOT_FOUND;
        return XB_MACHO_FILE_PROBE_ERROR;
    }
    if ((attributes & FILE_ATTRIBUTE_DIRECTORY) != 0u)
        return XB_MACHO_FILE_NOT_FOUND;
    return XB_MACHO_FILE_FOUND;
#else
    (void)candidate_path;
    (void)context;
    return XB_MACHO_FILE_PROBE_ERROR;
#endif
}

const char *xb_macho_file_resolver_status_name(
    xb_macho_file_resolver_status status) {
    switch (status) {
    case XB_MACHO_FILE_RESOLVER_OK: return "ok";
    case XB_MACHO_FILE_RESOLVER_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_FILE_RESOLVER_MALFORMED_CANDIDATE: return "malformed_candidate";
    case XB_MACHO_FILE_RESOLVER_NO_CANDIDATE: return "no_candidate";
    case XB_MACHO_FILE_RESOLVER_NOT_FOUND: return "not_found";
    case XB_MACHO_FILE_RESOLVER_PROBE_FAILED: return "probe_failed";
    case XB_MACHO_FILE_RESOLVER_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
