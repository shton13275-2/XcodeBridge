#ifndef XB9_OBJC_GUEST_MEMORY_H
#define XB9_OBJC_GUEST_MEMORY_H

#include "macho_runtime_application.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 64 images x 16 segments x two address aliases, plus 128 explicit ranges. */
#define XB9_OBJC_GUEST_MEMORY_MAX_REGIONS 2176u

typedef struct xb9_objc_guest_memory_region {
    uint64_t guest_base;
    uintptr_t host_base;
    size_t size;
} xb9_objc_guest_memory_region;

typedef enum xb9_objc_guest_memory_status {
    XB9_OBJC_GUEST_MEMORY_OK = 0,
    XB9_OBJC_GUEST_MEMORY_INVALID_ARGUMENT,
    XB9_OBJC_GUEST_MEMORY_BAD_STATE,
    XB9_OBJC_GUEST_MEMORY_ALREADY_SEALED,
    XB9_OBJC_GUEST_MEMORY_REGION_OVERLAP,
    XB9_OBJC_GUEST_MEMORY_CAPACITY_EXCEEDED,
    XB9_OBJC_GUEST_MEMORY_ADDRESS_OVERFLOW,
    XB9_OBJC_GUEST_MEMORY_MALFORMED_APPLICATION,
    XB9_OBJC_GUEST_MEMORY_NO_READABLE_REGIONS,
    XB9_OBJC_GUEST_MEMORY_UNREADABLE
} xb9_objc_guest_memory_status;

/*
 * Fixed-capacity, read-only guest address space.
 *
 * Add mapped application segments and explicitly trusted stack/buffer ranges,
 * then seal the space before passing it as the Objective-C dispatch memory
 * reader context. The table is immutable after sealing, so reads are safe
 * for concurrent and recursive dispatch calls.
 *
 * Every range maps a guest-visible address interval onto a host mapping
 * interval. Application segments are registered under both their preferred
 * guest VM address and their rebased host address (when different). The
 * caller may register a host stack interval as an identity-mapped range.
 *
 * The region table is caller-owned and must outlive every thunk/registry that
 * uses xb9_objc_guest_memory_space_read as its reader. Mapped application
 * allocations must remain mapped and retain their protections until then.
 * Explicit host ranges (such as stack intervals) must also remain committed,
 * readable, and at the same address until the final reader call has ended.
 *
 * Registration uses VirtualQuery to reject uncommitted, PAGE_NOACCESS, and
 * PAGE_GUARD ranges. This checks the current Windows page state; callers must
 * still prevent the underlying mapping or stack lifetime from ending after
 * registration and before the registry/thunks are destroyed.
 */
typedef struct xb9_objc_guest_memory_space {
    uint64_t owner_cookie;
    size_t region_count;
    uint8_t sealed;
    uint8_t reserved[7];
    xb9_objc_guest_memory_region regions[XB9_OBJC_GUEST_MEMORY_MAX_REGIONS];
} xb9_objc_guest_memory_space;

void xb9_objc_guest_memory_space_init(
    xb9_objc_guest_memory_space *space);

/* Add a checked guest-to-host readable range. Intersecting guest ranges are
 * rejected so every guest address has at most one translation. */
xb9_objc_guest_memory_status xb9_objc_guest_memory_space_add_region(
    xb9_objc_guest_memory_space *space,
    uint64_t guest_base,
    uintptr_t host_base,
    size_t size);

/* Register an explicitly trusted host memory range at the same guest address.
 * This is intended for a live guest stack or other caller-owned runtime data. */
xb9_objc_guest_memory_status xb9_objc_guest_memory_space_add_host_range(
    xb9_objc_guest_memory_space *space,
    const void *host_base,
    size_t size);

/* Add every readable segment from the already mapped root and dependency
 * images. The function is transactional: on failure the space is unchanged. */
xb9_objc_guest_memory_status xb9_objc_guest_memory_space_add_application(
    xb9_objc_guest_memory_space *space,
    const xb_macho_runtime_application_result *application);

/* Sorts and freezes the region table. No further region additions are allowed. */
xb9_objc_guest_memory_status xb9_objc_guest_memory_space_seal(
    xb9_objc_guest_memory_space *space);

/* Directly matches xb9_objc_guest_memory_read_fn. Reads must fit wholly inside
 * one registered readable region; partial and cross-region reads fail. */
int xb9_objc_guest_memory_space_read(
    void *context,
    uint64_t guest_address,
    void *out_buffer,
    size_t size);

const char *xb9_objc_guest_memory_status_name(
    xb9_objc_guest_memory_status status);

#ifdef __cplusplus
}
#endif

#endif
