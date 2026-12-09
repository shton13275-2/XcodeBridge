#include "objc_selrefs_plan.h"

#include <stdlib.h>
#include <string.h>

static int xb9_selrefs_valid_string(
    const char *value, size_t capacity, size_t *out_length) {
    const char *end;
    if (value == NULL || out_length == NULL) return 0;
    end = (const char *)memchr(value, '\0', capacity);
    if (end == NULL) return 0;
    *out_length = (size_t)(end - value);
    return *out_length != 0u;
}

static int xb9_selrefs_overlap(
    const void *left, size_t left_size,
    const void *right, size_t right_size) {
    uintptr_t left_address, right_address;
    if (left_size == 0u || right_size == 0u) return 0;
    if (left == NULL || right == NULL) return 1;
    left_address = (uintptr_t)left;
    right_address = (uintptr_t)right;
    if (left_size > UINTPTR_MAX - left_address ||
        right_size > UINTPTR_MAX - right_address)
        return 1;
    return left_address < right_address + right_size &&
           right_address < left_address + left_size;
}

static const xb_macho_runtime_dependency_mapping_image *
xb9_selrefs_find_mapping(
    const xb_macho_runtime_application_result *application,
    uint32_t discovery_index) {
    size_t i;
    for (i = 0u; i < application->dylibs.image_count; ++i) {
        if (application->dylibs.images[i].discovery_image_index ==
            discovery_index)
            return &application->dylibs.images[i];
    }
    return NULL;
}

static int xb9_selrefs_application_ready(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_application_result *application) {
    size_t dependency_count, i;
    if (discovery == NULL || application == NULL ||
        discovery->image_count == 0u ||
        discovery->image_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES ||
        discovery->images[0].is_root == 0u ||
        application->root_image.allocation == NULL ||
        application->root_image.allocation_size == 0u ||
        application->root_file_bytes == NULL ||
        application->root_file_size == 0u ||
        application->root_image.segment_count == 0u ||
        application->root_image.segment_count > XB_MACHO_MAX_SEGMENTS ||
        application->root_image.dependency_count !=
            discovery->images[0].dependency_count)
        return 0;
    if (application->root_image.chained_bind_count != 0u &&
        application->root_image.chained_binds_applied == 0)
        return 0;

    dependency_count = discovery->image_count - 1u;
    if (application->dylibs.image_count != dependency_count ||
        application->dylibs.transaction.image_count != dependency_count ||
        application->dylibs.transaction.status != XB_MACHO_RUNTIME_OK ||
        application->dylibs.transaction.bound_count != dependency_count)
        return 0;
    for (i = 0u; i < dependency_count; ++i) {
        const xb_macho_runtime_dependency_mapping_image *mapping =
            &application->dylibs.images[i];
        const xb_macho_dylib_runtime_image *runtime_image =
            &mapping->runtime_image;
        const xb_macho_runtime_image_result *transaction_image =
            &application->dylibs.transaction.images[i];
        if (mapping->discovery_image_index != (uint32_t)(i + 1u) ||
            runtime_image->file_bytes == NULL ||
            runtime_image->file_size == 0u ||
            runtime_image->mapped_image.allocation == NULL ||
            runtime_image->mapped_image.segment_count == 0u ||
            runtime_image->mapped_image.segment_count >
                XB_MACHO_DYLIB_MAX_SEGMENTS ||
            transaction_image->mapped == 0u ||
            transaction_image->bound == 0u ||
            transaction_image->last_lifecycle_state != XB_IMAGE_BOUND ||
            transaction_image->image_handle !=
                &application->dylibs.images[i].runtime_image.mapped_image ||
            strcmp(runtime_image->mapped_image.install_name,
                   discovery->images[i + 1u].install_name) != 0 ||
            strcmp(runtime_image->validated_plan.install_name,
                   discovery->images[i + 1u].install_name) != 0 ||
            runtime_image->validated_plan.dependency_count !=
                discovery->images[i + 1u].dependency_count ||
            (runtime_image->validated_plan.chained_bind_count != 0u &&
             runtime_image->chained_binds_applied == 0))
            return 0;
    }
    return 1;
}

static int xb9_selrefs_map_range(
    const xb_macho_runtime_application_result *application,
    size_t image_index, uint64_t guest_address, size_t range_size,
    uintptr_t *out_host_address) {
    const void *allocation;
    size_t allocation_size, segment_count, i;
    uint64_t minimum_vm;
    int matched = 0;
    if (application == NULL || out_host_address == NULL ||
        range_size == 0u ||
        image_index >= XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES)
        return 0;

    if (image_index == 0u) {
        const xb_macho_loaded_image *image = &application->root_image;
        allocation = image->allocation;
        allocation_size = image->allocation_size;
        minimum_vm = image->minimum_vm_address;
        segment_count = image->segment_count;
        if (allocation == NULL || guest_address < minimum_vm) return 0;
        for (i = 0u; i < segment_count; ++i) {
            const xb_macho_loaded_segment *segment = &image->segments[i];
            uint64_t delta;
            if (guest_address < segment->vm_address ||
                (segment->initial_protection & 1) != 1)
                continue;
            delta = guest_address - segment->vm_address;
            if (delta <= segment->vm_size &&
                (uint64_t)range_size <= segment->vm_size - delta) {
                matched = 1;
                break;
            }
        }
    } else {
        const xb_macho_runtime_dependency_mapping_image *mapping =
            xb9_selrefs_find_mapping(application, (uint32_t)image_index);
        const xb_macho_mapped_dylib *image;
        if (mapping == NULL) return 0;
        image = &mapping->runtime_image.mapped_image;
        allocation = image->allocation;
        allocation_size = image->allocation_size;
        minimum_vm = image->minimum_vm_address;
        segment_count = image->segment_count;
        if (allocation == NULL || guest_address < minimum_vm) return 0;
        for (i = 0u; i < segment_count; ++i) {
            const xb_macho_dylib_segment *segment = &image->segments[i];
            uint64_t delta;
            if (guest_address < segment->vm_address ||
                (segment->initial_protection & 1) != 1)
                continue;
            delta = guest_address - segment->vm_address;
            if (delta <= segment->vm_size &&
                (uint64_t)range_size <= segment->vm_size - delta) {
                matched = 1;
                break;
            }
        }
    }
    if (!matched) return 0;
    {
        uint64_t offset = guest_address - minimum_vm;
        uintptr_t base = (uintptr_t)allocation;
        if (offset > (uint64_t)SIZE_MAX ||
            offset > (uint64_t)allocation_size ||
            (uint64_t)range_size > (uint64_t)allocation_size - offset ||
            base > UINTPTR_MAX - (uintptr_t)offset ||
            base + (uintptr_t)offset > UINTPTR_MAX - range_size)
            return 0;
        *out_host_address = base + (uintptr_t)offset;
    }
    return 1;
}

xb9_objc_selrefs_plan_status xb9_objc_selrefs_plan_build(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_application_result *application,
    const xb9_objc_selrefs_image_view *image_views,
    size_t image_view_count,
    xb9_objc_runtime_selref_candidate *out_candidates,
    size_t candidate_capacity,
    size_t *out_candidate_count) {
    xb9_objc_runtime_selref_candidate *staged = NULL;
    size_t total = 0u, image_index, output_index = 0u;
    xb9_objc_selrefs_plan_status status = XB9_OBJC_SELREFS_PLAN_OK;

    if (out_candidate_count == NULL ||
        image_view_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES ||
        candidate_capacity > XB9_OBJC_METADATA_MAX_SELREFS)
        return XB9_OBJC_SELREFS_PLAN_INVALID_ARGUMENT;
    if (xb9_selrefs_overlap(
            out_candidate_count, sizeof(*out_candidate_count),
            out_candidates, candidate_capacity * sizeof(*out_candidates)) ||
        xb9_selrefs_overlap(
            out_candidate_count, sizeof(*out_candidate_count),
            discovery, discovery == NULL ? 0u : sizeof(*discovery)) ||
        xb9_selrefs_overlap(
            out_candidate_count, sizeof(*out_candidate_count),
            application, application == NULL ? 0u : sizeof(*application)) ||
        xb9_selrefs_overlap(
            out_candidate_count, sizeof(*out_candidate_count),
            image_views, image_view_count * sizeof(*image_views)) ||
        xb9_selrefs_overlap(
            out_candidates, candidate_capacity * sizeof(*out_candidates),
            discovery, discovery == NULL ? 0u : sizeof(*discovery)) ||
        xb9_selrefs_overlap(
            out_candidates, candidate_capacity * sizeof(*out_candidates),
            application, application == NULL ? 0u : sizeof(*application)) ||
        xb9_selrefs_overlap(
            out_candidates, candidate_capacity * sizeof(*out_candidates),
            image_views, image_view_count * sizeof(*image_views)))
        return XB9_OBJC_SELREFS_PLAN_INVALID_ARGUMENT;
    if (discovery == NULL || application == NULL ||
        (image_view_count != 0u && image_views == NULL) ||
        image_view_count != discovery->image_count ||
        (candidate_capacity != 0u && out_candidates == NULL))
        return XB9_OBJC_SELREFS_PLAN_INVALID_ARGUMENT;
    for (image_index = 0u; image_index < image_view_count; ++image_index) {
        const xb9_objc_selrefs_image_view *view = &image_views[image_index];
        size_t byte_count;
        if (view->selref_count > XB9_OBJC_METADATA_MAX_SELREFS ||
            view->selref_count > SIZE_MAX / sizeof(*view->selrefs))
            return XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH;
        byte_count = view->selref_count * sizeof(*view->selrefs);
        if (xb9_selrefs_overlap(
                out_candidate_count, sizeof(*out_candidate_count),
                view->selrefs, byte_count) ||
            xb9_selrefs_overlap(
                out_candidates,
                candidate_capacity * sizeof(*out_candidates),
                view->selrefs, byte_count))
            return XB9_OBJC_SELREFS_PLAN_INVALID_ARGUMENT;
    }
    /* All output-alias checks passed; valid calls now start with an empty count. */
    *out_candidate_count = 0u;

    if (!xb9_selrefs_application_ready(discovery, application))
        return XB9_OBJC_SELREFS_PLAN_MAPPING_NOT_READY;

    for (image_index = 0u; image_index < image_view_count; ++image_index) {
        const xb9_objc_selrefs_image_view *view = &image_views[image_index];
        const char *expected_name = image_index == 0u
            ? discovery->images[0].macho_path
            : discovery->images[image_index].install_name;
        if (view->install_name == NULL ||
            strcmp(view->install_name, expected_name) != 0 ||
            (view->selref_count != 0u && view->selrefs == NULL) ||
            view->selref_count > XB9_OBJC_METADATA_MAX_SELREFS ||
            view->selref_count > XB9_OBJC_METADATA_MAX_SELREFS - total)
            return XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH;
        total += view->selref_count;
    }
    if (total > candidate_capacity)
        return XB9_OBJC_SELREFS_PLAN_CAPACITY_EXCEEDED;
    if (total == 0u) return XB9_OBJC_SELREFS_PLAN_OK;

    staged = (xb9_objc_runtime_selref_candidate *)calloc(
        total, sizeof(*staged));
    if (staged == NULL) return XB9_OBJC_SELREFS_PLAN_ALLOCATION_FAILED;

    for (image_index = 0u; image_index < image_view_count; ++image_index) {
        const xb9_objc_selrefs_image_view *view = &image_views[image_index];
        size_t index;
        for (index = 0u; index < view->selref_count; ++index) {
            const xb9_objc_metadata_selref *metadata = &view->selrefs[index];
            xb9_objc_runtime_selref_candidate *candidate = &staged[output_index];
            size_t selector_length, prior;
            uint64_t mapped_pointer = 0u;
            if ((metadata->slot_vm_address & 7u) != 0u ||
                metadata->selector_vm_address == 0u ||
                !xb9_selrefs_valid_string(
                    metadata->selector, XB9_OBJC_METADATA_NAME_CAPACITY,
                    &selector_length)) {
                status = XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH;
                goto cleanup;
            }
            if (!xb9_selrefs_map_range(
                    application, image_index, metadata->slot_vm_address,
                    sizeof(uint64_t), &candidate->slot_host_address)) {
                status = XB9_OBJC_SELREFS_PLAN_SLOT_UNMAPPED;
                goto cleanup;
            }
            if (!xb9_selrefs_map_range(
                    application, image_index, metadata->selector_vm_address,
                    selector_length + 1u, &candidate->selector_host_address)) {
                status = XB9_OBJC_SELREFS_PLAN_SELECTOR_UNMAPPED;
                goto cleanup;
            }
            memcpy(&mapped_pointer,
                   (const void *)candidate->slot_host_address,
                   sizeof(mapped_pointer));
            if (mapped_pointer != (uint64_t)candidate->selector_host_address ||
                memcmp((const void *)candidate->selector_host_address,
                       metadata->selector, selector_length + 1u) != 0) {
                status = XB9_OBJC_SELREFS_PLAN_POINTER_MISMATCH;
                goto cleanup;
            }
            for (prior = 0u; prior < output_index; ++prior) {
                if (staged[prior].slot_host_address ==
                    candidate->slot_host_address) {
                    status = XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH;
                    goto cleanup;
                }
            }
            candidate->image_index = image_index;
            candidate->slot_vm_address = metadata->slot_vm_address;
            candidate->selector_vm_address = metadata->selector_vm_address;
            memcpy(candidate->selector, metadata->selector,
                   selector_length + 1u);
            ++output_index;
        }
    }
    if (total != 0u)
        memcpy(out_candidates, staged, total * sizeof(*staged));
    *out_candidate_count = total;

cleanup:
    free(staged);
    return status;
}

const char *xb9_objc_selrefs_plan_status_name(
    xb9_objc_selrefs_plan_status status) {
    switch (status) {
    case XB9_OBJC_SELREFS_PLAN_OK: return "ok";
    case XB9_OBJC_SELREFS_PLAN_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_OBJC_SELREFS_PLAN_MAPPING_NOT_READY: return "mapping_not_ready";
    case XB9_OBJC_SELREFS_PLAN_METADATA_MISMATCH: return "metadata_mismatch";
    case XB9_OBJC_SELREFS_PLAN_SLOT_UNMAPPED: return "slot_unmapped";
    case XB9_OBJC_SELREFS_PLAN_SELECTOR_UNMAPPED: return "selector_unmapped";
    case XB9_OBJC_SELREFS_PLAN_POINTER_MISMATCH: return "pointer_mismatch";
    case XB9_OBJC_SELREFS_PLAN_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB9_OBJC_SELREFS_PLAN_ALLOCATION_FAILED: return "allocation_failed";
    default: return "unknown";
    }
}
