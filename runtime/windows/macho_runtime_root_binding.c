#define WIN32_LEAN_AND_MEAN
#include "macho_runtime_root_binding.h"

#include <windows.h>
#include <string.h>

#include "macho_bind_apply.h"
#include "macho_runtime_classic_binding.h"

static const xb_macho_dylib_runtime_image *xb_root_find_runtime_image(
    const xb_macho_runtime_dependency_mapping_result *dylibs,
    uint32_t discovery_image_index) {
    size_t i;
    if (dylibs == NULL) return NULL;
    for (i = 0u; i < dylibs->image_count; ++i) {
        if (dylibs->images[i].discovery_image_index ==
            discovery_image_index) {
            if (i >= dylibs->transaction.image_count ||
                dylibs->transaction.images[i].bound == 0u ||
                dylibs->transaction.images[i].image_handle !=
                    &dylibs->images[i].runtime_image.mapped_image)
                return NULL;
            return &dylibs->images[i].runtime_image;
        }
    }
    return NULL;
}

static xb_macho_root_bind_status xb_root_build_segments(
    const xb_macho_loaded_image *root_image,
    xb_bind_segment *segments) {
    size_t i;
    if (root_image == NULL || segments == NULL ||
        root_image->allocation == NULL ||
        root_image->segment_count == 0u ||
        root_image->segment_count > XB_MACHO_MAX_SEGMENTS)
        return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

    for (i = 0u; i < root_image->segment_count; ++i) {
        const xb_macho_loaded_segment *segment = &root_image->segments[i];
        uint64_t offset;
        if (segment->vm_address < root_image->minimum_vm_address ||
            segment->vm_size == 0u ||
            segment->vm_size > (uint64_t)SIZE_MAX)
            return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;
        offset = segment->vm_address - root_image->minimum_vm_address;
        if (offset > root_image->allocation_size ||
            segment->vm_size >
                (uint64_t)root_image->allocation_size - offset)
            return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;
        segments[i].image_offset = offset;
        segments[i].size = segment->vm_size;
    }
    return XB_MACHO_ROOT_BIND_OK;
}

static int xb_root_restore_protections(
    const xb_macho_loaded_image *root_image,
    const xb_bind_segment *segments,
    const DWORD *old_protections,
    size_t protected_count) {
    int success = 1;
    while (protected_count > 0u) {
        DWORD ignored;
        size_t index = --protected_count;
        uint8_t *address =
            (uint8_t *)root_image->allocation +
            (size_t)segments[index].image_offset;
        SIZE_T size = (SIZE_T)segments[index].size;
        if (!VirtualProtect(address, size, old_protections[index], &ignored))
            success = 0;
    }
    return success;
}

xb_macho_root_bind_status xb_macho_bind_root_classic_imports(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const xb_macho_runtime_dependency_mapping_result *dylibs) {
    xb_bind_resolved_intent resolved_intents[XB_BIND_MAX_INTENTS];
    uint64_t resolved_addresses[XB_BIND_MAX_INTENTS];
    xb_bind_segment segments[XB_MACHO_MAX_SEGMENTS];
    DWORD old_protections[XB_MACHO_MAX_SEGMENTS];
    const xb_macho_runtime_discovered_image *root;
    size_t bind_count, i, protected_count = 0u;
    xb_macho_root_bind_status status;
    xb_bind_apply_status apply_status;

    if (discovery == NULL || root_image == NULL || dylibs == NULL ||
        discovery->image_count == 0u ||
        discovery->image_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES ||
        dylibs->image_count > XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES)
        return XB_MACHO_ROOT_BIND_INVALID_ARGUMENT;

    root = &discovery->images[0];
    if (root->is_root == 0u ||
        root_image->allocation == NULL ||
        root_image->bind_count > XB_BIND_MAX_INTENTS ||
        root_image->dependency_count != root->dependency_count ||
        root->dependency_count > XB_DYLIB_METADATA_MAX_DEPENDENCIES)
        return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

    bind_count = root_image->bind_count;
    if (bind_count == 0u) return XB_MACHO_ROOT_BIND_OK;
    if (dylibs->transaction.status != XB_MACHO_RUNTIME_OK ||
        dylibs->transaction.bound_count != dylibs->image_count)
        return XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE;

    status = xb_root_build_segments(root_image, segments);
    if (status != XB_MACHO_ROOT_BIND_OK) return status;
    memset(resolved_intents, 0, sizeof(resolved_intents));
    memset(resolved_addresses, 0, sizeof(resolved_addresses));
    memset(old_protections, 0, sizeof(old_protections));

    /* Resolve the exact dependency ordinal and export for every bind first. */
    for (i = 0u; i < bind_count; ++i) {
        const xb_bind_intent *intent = &root_image->bind_intents[i];
        const xb_macho_runtime_discovered_dependency *dependency;
        const xb_macho_dylib_runtime_image *target;
        uint64_t symbol_address;
        int symbol_status;

        const xb_macho_loaded_segment *site_segment;
        if (intent->dylib_ordinal == 0u ||
            (size_t)intent->dylib_ordinal > root->dependency_count ||
            intent->bind_type != 1u ||
            (size_t)intent->segment_index >= root_image->segment_count)
            return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

        site_segment = &root_image->segments[intent->segment_index];
        if (intent->segment_offset > site_segment->file_size ||
            sizeof(uint64_t) >
                site_segment->file_size - intent->segment_offset)
            return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

        dependency = &root->dependencies[(size_t)intent->dylib_ordinal - 1u];
        if (dependency->state != XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED ||
            dependency->resolved_image_index == 0u ||
            dependency->resolved_image_index >= discovery->image_count)
            return XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE;

        target = xb_root_find_runtime_image(
            dylibs, dependency->resolved_image_index);
        if (target == NULL || target->mapped_image.allocation == NULL ||
            target->file_bytes == NULL || target->file_size == 0u)
            return XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE;

        symbol_status = xb_macho_find_runtime_export(
            target, intent->symbol, &symbol_address);
        if (symbol_status != 1)
            return XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED;

        resolved_intents[i].segment_index = intent->segment_index;
        resolved_intents[i].segment_offset = intent->segment_offset;
        resolved_intents[i].addend = intent->addend;
        resolved_addresses[i] = symbol_address;
    }

    apply_status = xb_macho_validate_resolved_bind_batch(
        root_image->allocation_size,
        segments,
        root_image->segment_count,
        resolved_intents,
        resolved_addresses,
        bind_count);
    if (apply_status != XB_BIND_APPLY_OK)
        return XB_MACHO_ROOT_BIND_APPLY_FAILED;

    for (i = 0u; i < root_image->segment_count; ++i) {
        const xb_macho_loaded_segment *segment = &root_image->segments[i];
        uint8_t *address =
            (uint8_t *)root_image->allocation +
            (size_t)segments[i].image_offset;
        if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                            PAGE_READWRITE, &old_protections[i]))
            break;
        ++protected_count;
    }

    if (protected_count != root_image->segment_count) {
        (void)xb_root_restore_protections(
            root_image, segments, old_protections, protected_count);
        return XB_MACHO_ROOT_BIND_PROTECTION_FAILED;
    }

    apply_status = xb_macho_apply_resolved_bind_batch(
        (uint8_t *)root_image->allocation,
        root_image->allocation_size,
        segments,
        root_image->segment_count,
        resolved_intents,
        resolved_addresses,
        bind_count);

    if (!xb_root_restore_protections(
            root_image, segments, old_protections, protected_count))
        return XB_MACHO_ROOT_BIND_PROTECTION_FAILED;
    if (apply_status != XB_BIND_APPLY_OK)
        return XB_MACHO_ROOT_BIND_APPLY_FAILED;
    if (!FlushInstructionCache(
            GetCurrentProcess(), root_image->allocation,
            root_image->allocation_size))
        return XB_MACHO_ROOT_BIND_PROTECTION_FAILED;

    return XB_MACHO_ROOT_BIND_OK;
}

const char *xb_macho_root_bind_status_name(
    xb_macho_root_bind_status status) {
    switch (status) {
    case XB_MACHO_ROOT_BIND_OK: return "ok";
    case XB_MACHO_ROOT_BIND_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_ROOT_BIND_MALFORMED_IMAGE: return "malformed_image";
    case XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE:
        return "dependency_unavailable";
    case XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED: return "symbol_unresolved";
    case XB_MACHO_ROOT_BIND_APPLY_FAILED: return "apply_failed";
    case XB_MACHO_ROOT_BIND_PROTECTION_FAILED: return "protection_failed";
    default: return "unknown";
    }
}
