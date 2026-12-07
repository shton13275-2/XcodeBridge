#ifndef XCODEBRIDGE_MACHO_DYLIB_PATH_RESOLVER_H
#define XCODEBRIDGE_MACHO_DYLIB_PATH_RESOLVER_H

#include <stddef.h>
#include <stdint.h>
#include "macho_dylib_metadata.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_PATH_MAX_RUNPATHS 16u
#define XB_MACHO_PATH_MAX_CANDIDATES 16u
#define XB_MACHO_PATH_CAPACITY 512u

typedef enum xb_macho_path_status {
    XB_MACHO_PATH_OK = 0,
    XB_MACHO_PATH_INVALID_ARGUMENT,
    XB_MACHO_PATH_MALFORMED,
    XB_MACHO_PATH_UNSUPPORTED,
    XB_MACHO_PATH_NO_CANDIDATE,
    XB_MACHO_PATH_CAPACITY_EXCEEDED
} xb_macho_path_status;

/*
 * Paths are supplied by the caller. loader_image_path and executable_path
 * identify complete image paths; runpaths are the ordered LC_RPATH values
 * belonging to the image whose dependency is being resolved.
 */
typedef struct xb_macho_path_context {
    const char *loader_image_path;
    const char *executable_path;
    const char *const *runpaths;
    size_t runpath_count;
} xb_macho_path_context;

typedef struct xb_macho_path_candidate {
    char path[XB_MACHO_PATH_CAPACITY];
    /* UINT32_MAX for a direct path; otherwise the source runpath index. */
    uint32_t runpath_index;
} xb_macho_path_candidate;

/*
 * Produce ordered path candidates for one dylib install name.
 *
 * Supports absolute paths, @loader_path/<suffix>, @executable_path/<suffix>,
 * and @rpath/<suffix>. @rpath candidates are emitted in LC_RPATH order.
 * LC_RPATH entries may be absolute paths or use @loader_path/@executable_path.
 *
 * This is a bounded lexical candidate planner only: it does not normalize
 * dot segments, query the filesystem, select an existing file, interpret
 * platform fallback search paths, map an image, or load code.
 *
 * On failure, *candidate_count is zero and candidates is unchanged.
 */
xb_macho_path_status xb_macho_resolve_dylib_path_candidates(
    const char *install_name,
    const xb_macho_path_context *context,
    xb_macho_path_candidate *candidates,
    size_t candidate_capacity,
    size_t *candidate_count);

/*
 * Read LC_RPATH commands from the supplied loader image, then generate
 * ordered candidates for install_name. No filesystem access is performed.
 */
xb_macho_path_status xb_macho_resolve_dylib_path_candidates_from_image(
    const char *install_name,
    const char *loader_image_path,
    const char *executable_path,
    const uint8_t *loader_image_bytes,
    size_t loader_image_size,
    xb_macho_path_candidate *candidates,
    size_t candidate_capacity,
    size_t *candidate_count);

const char *xb_macho_path_status_name(xb_macho_path_status status);

#ifdef __cplusplus
}
#endif

#endif
