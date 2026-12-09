#include "objc_selrefs_plan.h"

#include <stdio.h>
#include <string.h>

#define TEST_VM_BASE UINT64_C(0x100000000)
#define TEST_IMAGE_SIZE 4096u

static int initialize(
    xb_macho_runtime_discovery_result *discovery,
    xb_macho_runtime_application_result *application,
    uint8_t *mapping,
    xb9_objc_selrefs_image_view *view,
    xb9_objc_metadata_selref refs[2]) {
    uint64_t pointer;
    memset(discovery, 0, sizeof(*discovery));
    memset(application, 0, sizeof(*application));
    memset(view, 0, sizeof(*view));
    memset(refs, 0, 2u * sizeof(*refs));
    discovery->image_count = 1u;
    discovery->images[0].is_root = 1u;
    memcpy(discovery->images[0].macho_path, "/Xcode",
           sizeof("/Xcode"));
    application->root_file_bytes = mapping;
    application->root_file_size = TEST_IMAGE_SIZE;
    application->root_image.allocation = mapping;
    application->root_image.allocation_size = TEST_IMAGE_SIZE;
    application->root_image.minimum_vm_address = TEST_VM_BASE;
    application->root_image.segment_count = 1u;
    application->root_image.segments[0].vm_address = TEST_VM_BASE;
    application->root_image.segments[0].vm_size = TEST_IMAGE_SIZE;
    application->root_image.segments[0].initial_protection = 1;
    application->dylibs.transaction.status = XB_MACHO_RUNTIME_OK;
    view->install_name = discovery->images[0].macho_path;
    view->selrefs = refs;
    view->selref_count = 2u;

    memcpy(mapping + 0x200u, "copy", sizeof("copy"));
    memcpy(mapping + 0x220u, "alloc", sizeof("alloc"));
    pointer = (uint64_t)(uintptr_t)(mapping + 0x200u);
    memcpy(mapping + 0x100u, &pointer, sizeof(pointer));
    pointer = (uint64_t)(uintptr_t)(mapping + 0x220u);
    memcpy(mapping + 0x108u, &pointer, sizeof(pointer));

    refs[0].slot_vm_address = TEST_VM_BASE + 0x100u;
    refs[0].selector_vm_address = TEST_VM_BASE + 0x200u;
    memcpy(refs[0].selector, "copy", sizeof("copy"));
    refs[1].slot_vm_address = TEST_VM_BASE + 0x108u;
    refs[1].selector_vm_address = TEST_VM_BASE + 0x220u;
    memcpy(refs[1].selector, "alloc", sizeof("alloc"));
    return 1;
}

static int test_mapped_pointer_validation(void) {
    xb_macho_runtime_discovery_result discovery;
    xb_macho_runtime_application_result application;
    xb9_objc_selrefs_image_view view;
    xb9_objc_metadata_selref refs[2];
    xb9_objc_runtime_selref_candidate candidates[2];
    uint8_t mapping[TEST_IMAGE_SIZE];
    size_t count = 0u;

    memset(mapping, 0, sizeof(mapping));
    initialize(&discovery, &application, mapping, &view, refs);
    if (xb9_objc_selrefs_plan_build(
            &discovery, &application, &view, 1u,
            candidates, 2u, &count) != XB9_OBJC_SELREFS_PLAN_OK ||
        count != 2u)
        return 1;
    if (candidates[0].image_index != 0u ||
        candidates[0].slot_host_address != (uintptr_t)(mapping + 0x100u) ||
        candidates[0].selector_host_address != (uintptr_t)(mapping + 0x200u) ||
        strcmp(candidates[0].selector, "copy") != 0 ||
        strcmp(candidates[1].selector, "alloc") != 0)
        return 2;

    count = 99u;
    candidates[0].image_index = 77u;
    memset(&candidates[0], 0, sizeof(candidates[0]));
    initialize(&discovery, &application, mapping, &view, refs);
    {
        uint64_t wrong = (uint64_t)(uintptr_t)(mapping + 0x220u);
        memcpy(mapping + 0x100u, &wrong, sizeof(wrong));
    }
    if (xb9_objc_selrefs_plan_build(
            &discovery, &application, &view, 1u,
            candidates, 2u, &count) !=
            XB9_OBJC_SELREFS_PLAN_POINTER_MISMATCH ||
        count != 0u || candidates[0].image_index != 0u)
        return 3;
    return 0;
}

static int test_identity_capacity_and_readiness(void) {
    xb_macho_runtime_discovery_result discovery;
    xb_macho_runtime_application_result application;
    xb9_objc_selrefs_image_view view;
    xb9_objc_metadata_selref refs[2];
    xb9_objc_runtime_selref_candidate candidates[2];
    uint8_t mapping[TEST_IMAGE_SIZE];
    size_t count = 0u;

    memset(mapping, 0, sizeof(mapping));
    initialize(&discovery, &application, mapping, &view, refs);
    if (xb9_objc_selrefs_plan_build(
            &discovery, &application, &view, 1u,
            candidates, 1u, &count) !=
            XB9_OBJC_SELREFS_PLAN_CAPACITY_EXCEEDED ||
        count != 0u)
        return 1;
    view.install_name = "/wrong";
    if (xb9_objc_selrefs_plan_build(
            &discovery, &application, &view, 1u,
            candidates, 2u, &count) !=
            XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH)
        return 2;
    view.install_name = discovery.images[0].macho_path;
    application.root_image.chained_bind_count = 1u;
    application.root_image.chained_binds_applied = 0;
    if (xb9_objc_selrefs_plan_build(
            &discovery, &application, &view, 1u,
            candidates, 2u, &count) !=
            XB9_OBJC_SELREFS_PLAN_MAPPING_NOT_READY)
        return 3;
    return 0;
}

int main(void) {
    int result = test_mapped_pointer_validation();
    if (result != 0) return 10 + result;
    result = test_identity_capacity_and_readiness();
    if (result != 0) return 20 + result;
    puts("XB9_123_MAPPED_SELREF_SLOT_AND_STRING_VALIDATION_OK");
    puts("XB9_123_DISCOVERY_IDENTITY_CAPACITY_AND_BIND_STATE_OK");
    return 0;
}
