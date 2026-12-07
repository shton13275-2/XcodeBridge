#ifndef XCODEBRIDGE_MACHO_DYLIB_IMAGE_MAPPER_H
#define XCODEBRIDGE_MACHO_DYLIB_IMAGE_MAPPER_H

/*
 * Bounded Windows mapper for a deliberately small MH_DYLIB subset.
 *
 * The mapper is for controlled fixtures and compatibility research only.
 * It accepts bounded x86_64 classic rebase/bind data and regular export tries,
 * and preflights a narrow chained-fixup subset for the runtime adapter.
 * The adapter applies supported same-image chained rebases and resolves
 * format-6 imports through exact dependency ordinals. It does not execute
 * mapped code or implement general dyld. Weak/lazy bind, unsupported pointer
 * formats, initializers, and other unsupported forms remain rejected.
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
    XB_MACHO_DYLIB_MAP_PROTECTION_FAILED,
    XB_MACHO_DYLIB_MAP_CLEANUP_FAILED
} xb_macho_dylib_map_status;

typedef struct xb_macho_dylib_segment {
    char name[16];
    uint64_t vm_address;
    uint64_t vm_size;
    uint64_t file_offset;
    uint64_t file_size;
    int32_t initial_protection;
} xb_macho_dylib_segment;

typedef struct xb_macho_dylib_image_plan {
    uint32_t format_version;
    size_t segment_count;
    uint64_t minimum_vm_address;
    uint64_t maximum_vm_address;
    size_t allocation_size;
    uint32_t rebase_stream_offset;
    uint32_t rebase_stream_size;
    uint32_t chained_fixups_offset;
    uint32_t chained_fixups_size;
    uint32_t chained_pointer_count;
    uint32_t chained_bind_count;
    uint32_t chained_rebase_count;
    uint32_t dependency_count;
    uint64_t chained_text_vm_address;
    char install_name[XB_MACHO_DYLIB_NAME_CAPACITY];
    xb_macho_dylib_segment segments[XB_MACHO_DYLIB_MAX_SEGMENTS];
} xb_macho_dylib_image_plan;

#define XB_MACHO_DYLIB_PLAN_VERSION 4u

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
 * Perform read-only validation and produce a bounded mapping plan.
 *
 * This function never reserves guest memory. Supported load commands are
 * LC_SEGMENT_64 (without sections), one LC_ID_DYLIB, recognized dylib
 * dependency declarations, LC_RPATH, LC_SYMTAB, LC_DYLD_INFO[_ONLY] with
 * bounded pointer-rebase and regular bind/export streams, LC_DYLD_EXPORTS_TRIE,
 * and LC_DYLD_CHAINED_FIXUPS with a narrow x86_64 format-6 subset. Chained
 * rebases and supported import binds are applied transactionally by the
 * runtime adapter. Weak/lazy bind, unsupported chained formats, initializers,
 * and unknown commands are rejected.
 */
xb_macho_dylib_map_status xb_macho_validate_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_dylib_image_plan *out_plan);

/*
 * Map only when a previously produced plan still matches a fresh validation
 * of the supplied bytes. The plan is a value object and may be copied.
 * If post-allocation protection setup fails and release also fails, this
 * returns CLEANUP_FAILED and out_image retains ownership of the allocation.
 */
xb_macho_dylib_map_status xb_macho_map_validated_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    const xb_macho_dylib_image_plan *validated_plan,
    xb_macho_mapped_dylib *out_image);

/* Convenience validate-and-map entry point. */
xb_macho_dylib_map_status xb_macho_map_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_mapped_dylib *out_image);

/*
 * Release a mapped dylib. Returns nonzero only when ownership was released.
 * On VirtualFree failure, the structure is preserved so the allocation can
 * still be tracked and release can be retried.
 */
int xb_macho_unmap_dylib_image(xb_macho_mapped_dylib *image);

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
