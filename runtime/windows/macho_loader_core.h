#ifndef XCODEBRIDGE_MACHO_LOADER_CORE_H
#define XCODEBRIDGE_MACHO_LOADER_CORE_H

/*
 * XcodeBridge bounded Windows Mach-O loader core.
 *
 * This is an experimental x86_64 MH_EXECUTE loader for controlled fixtures.
 * It is not a general-purpose macOS process loader and must not be used to
 * execute untrusted binaries.
 */
#include <stddef.h>
#include <stdint.h>
#include "macho_bind_stream.h"

#ifdef _WIN32
#include <windows.h>
#else
#error "The XB9 Windows Mach-O loader core is Windows-only."
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_MAX_SEGMENTS 16u
#define XB_MACHO_MAX_FIXUPS 256u
#define XB_MACHO_MAX_DEPENDENCIES 32u

typedef struct xb_macho_loaded_segment {
    uint64_t vm_address;
    uint64_t vm_size;
    uint64_t file_offset;
    uint64_t file_size;
    int32_t initial_protection;
} xb_macho_loaded_segment;

typedef enum xb_macho_status {
    XB_MACHO_OK = 0,
    XB_MACHO_INVALID_ARGUMENT,
    XB_MACHO_IO_OR_FORMAT_ERROR,
    XB_MACHO_UNSUPPORTED_IMAGE,
    XB_MACHO_INVALID_REBASE,
    XB_MACHO_ALLOCATION_FAILED,
    XB_MACHO_PROTECTION_FAILED
} xb_macho_status;

typedef struct xb_macho_loaded_image {
    void *allocation;
    size_t allocation_size;
    uint64_t preferred_base;
    uint64_t minimum_vm_address;
    uintptr_t entry_address;
    size_t segment_count;
    size_t fixup_count;
    size_t dependency_count;
    size_t bind_count;
    int allocation_attempted;
    xb_macho_loaded_segment segments[XB_MACHO_MAX_SEGMENTS];
    xb_bind_intent bind_intents[XB_BIND_MAX_INTENTS];
} xb_macho_loaded_image;

/*
 * Parse, validate, map, rebase, and protect a bounded synthetic Mach-O image.
 * Supported commands: LC_SEGMENT_64, LC_MAIN, bounded dylib load commands,
 * LC_RPATH, and optional LC_DYLD_INFO_ONLY. Dylib load commands and LC_RPATH
 * are structurally validated and retained as dependency metadata for the
 * application layer. Supported fixups: classic REBASE_TYPE_POINTER with
 * bounded SET_TYPE, SET_SEGMENT_AND_OFFSET_ULEB, DO_REBASE_IMM_TIMES,
 * DO_REBASE_ULEB_TIMES, DONE, and regular pointer-bind opcodes. Positive bind
 * ordinals are retained as intents and resolved by the application layer.
 * Weak/lazy binds, special ordinals, root chained fixups, and initializers
 * remain unsupported.
 *
 * The function validates the complete image and every fixup before allocating
 * guest memory. On failure, out_image is zeroed and status explains the stage.
 */
xb_macho_status xb_macho_load_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_loaded_image *out_image);

/*
 * Release a successfully loaded image. Returns nonzero when the mapping is
 * released (or the image was already empty); preserves state on VirtualFree
 * failure so callers can retry cleanup.
 */
int xb_macho_release_image(xb_macho_loaded_image *image);

/* Compatibility wrapper; use xb_macho_release_image when cleanup must be observed. */
void xb_macho_unload_image(xb_macho_loaded_image *image);

/* Translate a preferred guest VM address into the current Windows mapping. */
void *xb_macho_vm_address_to_host(
    const xb_macho_loaded_image *image,
    uint64_t guest_vm_address);

/* Return a stable diagnostic label for logs and tests. */
const char *xb_macho_status_name(xb_macho_status status);

#ifdef __cplusplus
}
#endif

#endif
