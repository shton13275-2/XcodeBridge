#ifndef XB9_OBJC_SELREFS_PLAN_H
#define XB9_OBJC_SELREFS_PLAN_H

#include "objc_runtime_registration_plan.h"
#include "objc_selrefs_reader.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xb9_objc_selrefs_image_view {
    /* Root: discovery.images[0].macho_path; dependencies: install_name. */
    const char *install_name;
    const xb9_objc_metadata_selref *selrefs;
    size_t selref_count;
} xb9_objc_selrefs_image_view;

typedef struct xb9_objc_runtime_selref_candidate {
    size_t image_index;
    uint64_t slot_vm_address;
    uint64_t selector_vm_address;
    uintptr_t slot_host_address;
    uintptr_t selector_host_address;
    char selector[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_runtime_selref_candidate;

typedef enum xb9_objc_selrefs_plan_status {
    XB9_OBJC_SELREFS_PLAN_OK = 0,
    XB9_OBJC_SELREFS_PLAN_INVALID_ARGUMENT,
    XB9_OBJC_SELREFS_PLAN_MAPPING_NOT_READY,
    XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH,
    XB9_OBJC_SELREFS_PLAN_SLOT_UNMAPPED,
    XB9_OBJC_SELREFS_PLAN_SELECTOR_UNMAPPED,
    XB9_OBJC_SELREFS_PLAN_POINTER_MISMATCH,
    XB9_OBJC_SELREFS_PLAN_CAPACITY_EXCEEDED,
    XB9_OBJC_SELREFS_PLAN_ALLOCATION_FAILED
} xb9_objc_selrefs_plan_status;

/*
 * Join parser inventory with already mapped images. The slot must be readable,
 * the selector string must be readable, and the pointer currently stored in
 * each mapped __objc_selrefs slot must equal that mapped string address.
 * Image order and names are matched exactly to the discovery snapshot.
 *
 * This creates immutable candidates only. It does not rewrite selector slots
 * or execute Objective-C code. Results are staged and copied on full success.
 */
xb9_objc_selrefs_plan_status xb9_objc_selrefs_plan_build(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_application_result *application,
    const xb9_objc_selrefs_image_view *image_views,
    size_t image_view_count,
    xb9_objc_runtime_selref_candidate *out_candidates,
    size_t candidate_capacity,
    size_t *out_candidate_count);

const char *xb9_objc_selrefs_plan_status_name(
    xb9_objc_selrefs_plan_status status);

#ifdef __cplusplus
}
#endif
#endif
