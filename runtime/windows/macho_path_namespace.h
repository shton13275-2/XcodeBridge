#ifndef XCODEBRIDGE_MACHO_PATH_NAMESPACE_H
#define XCODEBRIDGE_MACHO_PATH_NAMESPACE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_NAMESPACE_MAX_MAPPINGS 8u
#define XB_MACHO_NAMESPACE_PATH_CAPACITY 512u

typedef struct xb_macho_path_mapping {
    const char *macho_prefix;
    const char *host_prefix;
} xb_macho_path_mapping;

typedef enum xb_macho_namespace_status {
    XB_MACHO_NAMESPACE_OK = 0,
    XB_MACHO_NAMESPACE_INVALID_ARGUMENT,
    XB_MACHO_NAMESPACE_MALFORMED_MAPPING,
    XB_MACHO_NAMESPACE_UNMAPPED_PATH,
    XB_MACHO_NAMESPACE_PATH_TRAVERSAL,
    XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED
} xb_macho_namespace_status;

/*
 * Translate an absolute POSIX Mach-O path into a configured host path.
 * The most-specific component-boundary prefix wins. The destination prefix
 * must be a drive-rooted or UNC Windows path. POSIX separators in the suffix
 * become backslashes. Dot and dot-dot path components are rejected.
 *
 * This performs lexical translation only: it does not access the filesystem,
 * resolve symlinks, or guarantee that the mapped path exists.
 *
 * On failure, host_path is unchanged.
 */
xb_macho_namespace_status xb_macho_translate_path(
    const char *macho_path,
    const xb_macho_path_mapping *mappings,
    size_t mapping_count,
    char *host_path,
    size_t host_path_capacity);

const char *xb_macho_namespace_status_name(
    xb_macho_namespace_status status);

#ifdef __cplusplus
}
#endif

#endif
