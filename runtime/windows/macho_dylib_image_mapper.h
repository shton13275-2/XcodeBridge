#ifndef XCODEBRIDGE_MACHO_DYLIB_IMAGE_MAPPER_H
#define XCODEBRIDGE_MACHO_DYLIB_IMAGE_MAPPER_H

/*
 * Bounded Windows mapper for a deliberately small MH_DYLIB subset.
 *
 * The mapper is for controlled fixtures and compatibility research only.
 * It does not bind imports, apply rebases/chained fixups, run initializers,
 * or invoke code from the mapped image. Do not use it with untrusted files.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
#else
#error "The XB9 Windows dylib mapper is Windows-only."
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_DYLIB_MAX_SEGMENTS 16u
#define XB_MACHO_DYLIB_NAME_CAPACITY 256u
#define XB_MACHO_DYLIB_MAX_VM_SPAN (64u * 1024u * 1024u)

typedef enum xb_macho_dylib_map_status {
    XB_MACHO_DYLIB_MAP_OK = 0,
    XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT,
    XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE,
    XB_MACHO_DYLIB_MAP_MALFORMED,
    XB_MACHO_DYLIB_MAP_CAPACITY_EXCEEDED,
    XB_MACHO_DYLIB_MAP_ALLOCATION_FAILED,
    XB_MACHO_DYLIB_MAP_PROTECTION_FAILED
} xb_macho_dylib_map_status;

typedef struct xb_macho_dylib_segment {
    char name[16];
    uint64_t vm_address;
    uint64_t vm_size;
    uint64_t file_offset;
    uint64_t file_size;
    int32_t initial_protection;
} xb_macho_dylib_segment;

typedef struct xb_macho_mapped_dylib {
    void *allocation;
    size_t allocation_size;
    uint64_t preferred_base;
    uint64_t minimum_vm_address;
    size_t segment_count;
    char install_name[XB_MACHO_DYLIB_NAME_CAPACITY];
    xb_macho_dylib_segment segments[XB_MACHO_DYLIB_MAX_SEGMENTS];
    int allocation_attempted;
} xb_macho_mapped_dylib;

/*
 * Validate, map, copy, and protect a bounded x86_64 MH_DYLIB.
 *
 * Supported load commands are exactly LC_SEGMENT_64 (without sections) and
 * one LC_ID_DYLIB. Images containing dependency commands, dyld rebase/bind
 * streams, chained fixups, exports, initializers, or other load commands are
 * rejected before allocation. Every file-backed segment is copied into a
 * zero-initialized image allocation. VM gaps remain PAGE_NOACCESS.
 *
 * The mapper does not apply relocations or import bindings. Consequently,
 * this API is only useful for controlled no-fixup dylib fixtures at this
 * stage. A successful result does not mean the image is ready to execute.
 */
xb_macho_dylib_map_status xb_macho_map_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_mapped_dylib *out_image);

/* Release a successfully mapped dylib. Safe on a zeroed structure. */
void xb_macho_unmap_dylib_image(xb_macho_mapped_dylib *image);

/* Translate a preferred VM address only when it falls inside a mapped segment. */
void *xb_macho_dylib_vm_address_to_host(
    const xb_macho_mapped_dylib *image,
    uint64_t guest_vm_address);

/* Stable status label for diagnostics and tests. */
const char *xb_macho_dylib_map_status_name(xb_macho_dylib_map_status status);

#ifdef __cplusplus
}
#endif

#endif
