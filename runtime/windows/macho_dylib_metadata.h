#ifndef XCODEBRIDGE_MACHO_DYLIB_METADATA_H
#define XCODEBRIDGE_MACHO_DYLIB_METADATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_DYLIB_METADATA_MAX_DEPENDENCIES 32u
#define XB_DYLIB_METADATA_NAME_CAPACITY 256u
#define XB_DYLIB_METADATA_MAX_RPATHS 16u

#define XB_MACHO_LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define XB_MACHO_LC_ID_DYLIB UINT32_C(0x0000000D)
#define XB_MACHO_LC_LOAD_WEAK_DYLIB UINT32_C(0x80000018)
#define XB_MACHO_LC_REEXPORT_DYLIB UINT32_C(0x8000001F)
#define XB_MACHO_LC_LAZY_LOAD_DYLIB UINT32_C(0x00000020)
#define XB_MACHO_LC_LOAD_UPWARD_DYLIB UINT32_C(0x80000023)

typedef enum xb_dylib_metadata_status {
    XB_DYLIB_METADATA_OK = 0,
    XB_DYLIB_METADATA_INVALID_ARGUMENT,
    XB_DYLIB_METADATA_MALFORMED,
    XB_DYLIB_METADATA_CAPACITY_EXCEEDED
} xb_dylib_metadata_status;

typedef struct xb_dylib_dependency {
    char install_name[XB_DYLIB_METADATA_NAME_CAPACITY];
    uint32_t timestamp;
    uint32_t current_version;
    uint32_t compatibility_version;
    uint32_t command;
} xb_dylib_dependency;

/*
 * Metadata-only inspection of a 64-bit x86_64 Mach-O load-command table.
 * Recognizes LC_LOAD_DYLIB, LC_ID_DYLIB, weak, re-export, lazy, and upward\n * dylib commands; validates bounded strings and
 * command extents, and copies dependency metadata to caller-owned storage.
 * It never opens paths, loads images, resolves symbols, or executes code.
 *
 * On any error, *dependency_count is zero and no partial result is promised.
 * Unknown commands are skipped after their generic command extent is checked.
 */
xb_dylib_metadata_status xb_macho_inspect_dylib_metadata(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_dylib_dependency *dependencies,
    size_t dependency_capacity,
    size_t *dependency_count);

/*
 * Extract LC_RPATH strings from a bounded 64-bit x86_64 Mach-O load-command
 * table. The returned strings preserve command order and lexical spelling.
 * On failure, *runpath_count is zero and runpaths is unchanged.
 */
xb_dylib_metadata_status xb_macho_inspect_rpaths(
    const uint8_t *file_bytes,
    size_t file_size,
    char (*runpaths)[XB_DYLIB_METADATA_NAME_CAPACITY],
    size_t runpath_capacity,
    size_t *runpath_count);

const char *xb_dylib_metadata_status_name(xb_dylib_metadata_status status);

#ifdef __cplusplus
}
#endif

#endif
