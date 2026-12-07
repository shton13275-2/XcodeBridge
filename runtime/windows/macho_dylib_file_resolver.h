#ifndef XCODEBRIDGE_MACHO_DYLIB_FILE_RESOLVER_H
#define XCODEBRIDGE_MACHO_DYLIB_FILE_RESOLVER_H

#include <stddef.h>
#include "macho_dylib_path_resolver.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xb_macho_file_probe_result {
    XB_MACHO_FILE_FOUND = 0,
    XB_MACHO_FILE_NOT_FOUND,
    XB_MACHO_FILE_PROBE_ERROR
} xb_macho_file_probe_result;

typedef enum xb_macho_file_resolver_status {
    XB_MACHO_FILE_RESOLVER_OK = 0,
    XB_MACHO_FILE_RESOLVER_INVALID_ARGUMENT,
    XB_MACHO_FILE_RESOLVER_MALFORMED_CANDIDATE,
    XB_MACHO_FILE_RESOLVER_NO_CANDIDATE,
    XB_MACHO_FILE_RESOLVER_NOT_FOUND,
    XB_MACHO_FILE_RESOLVER_PROBE_FAILED,
    XB_MACHO_FILE_RESOLVER_CAPACITY_EXCEEDED
} xb_macho_file_resolver_status;

/*
 * The host supplies a filesystem probe. It must return FOUND only for a
 * usable regular file, NOT_FOUND when the candidate does not exist, and
 * PROBE_ERROR when the filesystem could not be queried reliably.
 *
 * The callback may translate a Mach-O path into the host's mounted macOS
 * filesystem namespace before checking it. This module does not perform
 * path translation or open the file.
 */
typedef xb_macho_file_probe_result (*xb_macho_file_probe_fn)(
    const char *candidate_path,
    void *context);

/*
 * Select the first existing candidate in dyld search order.
 *
 * Candidate paths are checked sequentially and the first FOUND result wins.
 * A probe error stops resolution rather than silently skipping a path.
 * On failure, *selected_index is SIZE_MAX and selected_candidate is unchanged.
 */
xb_macho_file_resolver_status xb_macho_select_existing_dylib_candidate(
    const xb_macho_path_candidate *candidates,
    size_t candidate_count,
    xb_macho_file_probe_fn probe,
    void *probe_context,
    xb_macho_path_candidate *selected_candidate,
    size_t *selected_index);

/*
 * Windows host probe for UTF-8 paths already translated into the host
 * filesystem namespace. POSIX Mach-O paths still require a caller-provided
 * namespace mapper before this probe can be used.
 */
xb_macho_file_probe_result xb_macho_windows_file_probe(
    const char *candidate_path,
    void *context);

const char *xb_macho_file_resolver_status_name(
    xb_macho_file_resolver_status status);

#ifdef __cplusplus
}
#endif

#endif
