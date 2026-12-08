#define WIN32_LEAN_AND_MEAN
#include "macho_runtime_root_binding.h"

#include <windows.h>
#include <string.h>

#include "macho_bind_apply.h"
#include "macho_chained_fixups.h"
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

xb_macho_root_bind_status xb_macho_bind_root_classic_imports_with_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const xb_macho_runtime_dependency_mapping_result *dylibs,
    const xb_macho_import_bridge_registry *bridge_registry) {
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
    if (xb_macho_validate_import_bridge_registry(bridge_registry) !=
        XB_MACHO_IMPORT_BRIDGE_OK)
        return XB_MACHO_ROOT_BIND_INVALID_BRIDGE_REGISTRY;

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
        if (xb_macho_select_import_bridge(
                bridge_registry, intent->symbol, symbol_address,
                &symbol_address, NULL) != XB_MACHO_IMPORT_BRIDGE_OK)
            return XB_MACHO_ROOT_BIND_INVALID_BRIDGE_REGISTRY;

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

static int xb_root_add_signed(
    uint64_t base, int64_t addend, uint64_t *out_value) {
    if (out_value == NULL) return 0;
    if (addend >= 0) {
        uint64_t positive = (uint64_t)addend;
        if (positive > UINT64_MAX - base) return 0;
        *out_value = base + positive;
    } else {
        uint64_t magnitude = (uint64_t)(-(addend + 1)) + 1u;
        if (magnitude > base) return 0;
        *out_value = base - magnitude;
    }
    return 1;
}

xb_macho_root_bind_status xb_macho_bind_root_chained_imports_with_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const uint8_t *root_file_bytes,
    size_t root_file_size,
    const xb_macho_runtime_dependency_mapping_result *dylibs,
    const xb_macho_import_bridge_registry *bridge_registry) {
    xb_chained_segment_layout layouts[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb_chained_fixup_intent *intents = NULL;
    xb_bind_resolved_intent *resolved_intents = NULL;
    uint64_t *resolved_addresses = NULL;
    xb_bind_segment segments[XB_MACHO_MAX_SEGMENTS];
    DWORD old_protections[XB_MACHO_MAX_SEGMENTS];
    xb_chained_fixups_summary summary;
    const xb_macho_runtime_discovered_image *root;
    size_t intent_count = 0u, bind_count = 0u, i, protected_count = 0u;
    size_t intent_bytes, resolved_bytes, address_bytes;
    xb_chained_fixups_status collect_status;
    xb_bind_apply_status apply_status;
    xb_macho_root_bind_status status = XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

    if (discovery == NULL || root_image == NULL || dylibs == NULL ||
        discovery->image_count == 0u ||
        discovery->image_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES)
        return XB_MACHO_ROOT_BIND_INVALID_ARGUMENT;
    if (xb_macho_validate_import_bridge_registry(bridge_registry) !=
        XB_MACHO_IMPORT_BRIDGE_OK)
        return XB_MACHO_ROOT_BIND_INVALID_BRIDGE_REGISTRY;
    root = &discovery->images[0];
    if (root->is_root == 0u ||
        root_image->allocation == NULL ||
        root_image->dependency_count != root->dependency_count)
        return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

    if (root_image->chained_fixups_size == 0u) {
        return root_image->chained_fixups_offset == 0u &&
               root_image->chained_pointer_count == 0u &&
               root_image->chained_bind_count == 0u &&
               root_image->chained_rebase_count == 0u &&
               root_image->chained_text_vm_address == 0u
            ? XB_MACHO_ROOT_BIND_OK
            : XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;
    }
    if (root_image->chained_binds_applied)
        return XB_MACHO_ROOT_BIND_OK;
    if (root_file_bytes == NULL || root_file_size == 0u ||
        root_image->chained_fixups_offset > root_file_size ||
        root_image->chained_fixups_size >
            root_file_size - root_image->chained_fixups_offset ||
        root_image->chained_pointer_count > XB_CHAINED_FIXUPS_MAX_POINTERS ||
        root_image->chained_bind_count > root_image->chained_pointer_count ||
        root_image->chained_rebase_count > root_image->chained_pointer_count ||
        (uint64_t)root_image->chained_bind_count +
            root_image->chained_rebase_count !=
            root_image->chained_pointer_count)
        return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

    if (root_image->chained_pointer_count == 0u) {
        root_image->chained_binds_applied = 1;
        return XB_MACHO_ROOT_BIND_OK;
    }
    if (root_image->segment_count == 0u ||
        root_image->segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS ||
        root_image->segment_count > XB_MACHO_MAX_SEGMENTS)
        return XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;

    memset(layouts, 0, sizeof(layouts));
    memset(old_protections, 0, sizeof(old_protections));
    status = xb_root_build_segments(root_image, segments);
    if (status != XB_MACHO_ROOT_BIND_OK) return status;
    for (i = 0u; i < root_image->segment_count; ++i) {
        layouts[i].vm_address = root_image->segments[i].vm_address;
        layouts[i].vm_size = root_image->segments[i].vm_size;
        layouts[i].file_offset = root_image->segments[i].file_offset;
        layouts[i].file_size = root_image->segments[i].file_size;
    }

    if ((size_t)root_image->chained_pointer_count >
        SIZE_MAX / sizeof(*intents))
        goto cleanup;
    intent_bytes = (size_t)root_image->chained_pointer_count *
                   sizeof(*intents);
    intents = (xb_chained_fixup_intent *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, intent_bytes);
    if (intents == NULL) {
        status = XB_MACHO_ROOT_BIND_APPLY_FAILED;
        goto cleanup;
    }
    collect_status = xb_macho_collect_chained_fixups(
        root_file_bytes, root_file_size,
        root_image->chained_fixups_offset,
        root_image->chained_fixups_size,
        layouts, root_image->segment_count,
        root_image->chained_text_vm_address,
        root_image->dependency_count,
        intents, root_image->chained_pointer_count,
        &intent_count, &summary);
    if (collect_status != XB_CHAINED_FIXUPS_OK ||
        intent_count != root_image->chained_pointer_count ||
        summary.pointer_count != root_image->chained_pointer_count ||
        summary.bind_count != root_image->chained_bind_count ||
        summary.rebase_count != root_image->chained_rebase_count ||
        summary.segment_count != root_image->segment_count)
        goto cleanup;

    if (summary.bind_count == 0u) {
        root_image->chained_binds_applied = 1;
        status = XB_MACHO_ROOT_BIND_OK;
        goto cleanup;
    }
    if (dylibs->transaction.status != XB_MACHO_RUNTIME_OK ||
        dylibs->transaction.bound_count != dylibs->image_count) {
        status = XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE;
        goto cleanup;
    }

    if ((size_t)summary.bind_count > SIZE_MAX / sizeof(*resolved_intents) ||
        (size_t)summary.bind_count > SIZE_MAX / sizeof(*resolved_addresses))
        goto cleanup;
    resolved_bytes = (size_t)summary.bind_count * sizeof(*resolved_intents);
    address_bytes = (size_t)summary.bind_count * sizeof(*resolved_addresses);
    resolved_intents = (xb_bind_resolved_intent *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, resolved_bytes);
    resolved_addresses = (uint64_t *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, address_bytes);
    if (resolved_intents == NULL || resolved_addresses == NULL) {
        status = XB_MACHO_ROOT_BIND_APPLY_FAILED;
        goto cleanup;
    }

    for (i = 0u; i < intent_count; ++i) {
        const xb_chained_fixup_intent *intent = &intents[i];
        const xb_macho_runtime_discovered_dependency *dependency;
        const xb_macho_dylib_runtime_image *target;
        const char *symbol_name;
        uint64_t symbol_address, base_with_import_addend;
        uint64_t name_offset = intent->symbol_name_file_offset;
        int symbol_status;

        if (intent->kind != (uint8_t)XB_CHAINED_FIXUP_BIND) continue;
        if ((size_t)intent->segment_index >= root_image->segment_count ||
            intent->symbol_name_length == 0u ||
            name_offset >= root_file_size ||
            (uint64_t)intent->symbol_name_length >=
                (uint64_t)root_file_size - name_offset ||
            root_file_bytes[(size_t)(
                name_offset + intent->symbol_name_length)] != 0u ||
            memchr(root_file_bytes + (size_t)name_offset, 0,
                   intent->symbol_name_length) != NULL ||
            intent->library_ordinal <= 0 ||
            (size_t)intent->library_ordinal > root->dependency_count) {
            status = XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;
            goto cleanup;
        }

        dependency = &root->dependencies[
            (size_t)intent->library_ordinal - 1u];
        if (dependency->state != XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED ||
            dependency->resolved_image_index == 0u ||
            dependency->resolved_image_index >= discovery->image_count) {
            status = XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE;
            goto cleanup;
        }
        target = xb_root_find_runtime_image(
            dylibs, dependency->resolved_image_index);
        if (target == NULL || target->mapped_image.allocation == NULL ||
            target->file_bytes == NULL || target->file_size == 0u) {
            status = XB_MACHO_ROOT_BIND_DEPENDENCY_UNAVAILABLE;
            goto cleanup;
        }
        symbol_name = (const char *)(
            root_file_bytes + (size_t)name_offset);
        symbol_status = xb_macho_find_runtime_export(
            target, symbol_name, &symbol_address);
        if (symbol_status != 1) {
            status = XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED;
            goto cleanup;
        }
        if (xb_macho_select_import_bridge(
                bridge_registry, symbol_name, symbol_address,
                &symbol_address, NULL) != XB_MACHO_IMPORT_BRIDGE_OK) {
            status = XB_MACHO_ROOT_BIND_INVALID_BRIDGE_REGISTRY;
            goto cleanup;
        }
        if (!xb_root_add_signed(
                symbol_address, intent->import_addend,
                &base_with_import_addend)) {
            status = XB_MACHO_ROOT_BIND_SYMBOL_UNRESOLVED;
            goto cleanup;
        }

        resolved_intents[bind_count].segment_index = intent->segment_index;
        resolved_intents[bind_count].segment_offset = intent->segment_offset;
        resolved_intents[bind_count].addend = intent->pointer_addend;
        resolved_addresses[bind_count] = base_with_import_addend;
        ++bind_count;
    }
    if (bind_count != (size_t)summary.bind_count) {
        status = XB_MACHO_ROOT_BIND_MALFORMED_IMAGE;
        goto cleanup;
    }

    apply_status = xb_macho_validate_resolved_bind_batch(
        root_image->allocation_size, segments, root_image->segment_count,
        resolved_intents, resolved_addresses, bind_count);
    if (apply_status != XB_BIND_APPLY_OK) {
        status = XB_MACHO_ROOT_BIND_APPLY_FAILED;
        goto cleanup;
    }

    for (i = 0u; i < root_image->segment_count; ++i) {
        const xb_macho_loaded_segment *segment = &root_image->segments[i];
        uint8_t *address = (uint8_t *)root_image->allocation +
                           (size_t)segments[i].image_offset;
        if (segment->vm_size > (uint64_t)SIZE_MAX ||
            !VirtualProtect(address, (SIZE_T)segment->vm_size,
                            PAGE_READWRITE, &old_protections[i]))
            break;
        ++protected_count;
    }
    if (protected_count != root_image->segment_count) {
        (void)xb_root_restore_protections(
            root_image, segments, old_protections, protected_count);
        status = XB_MACHO_ROOT_BIND_PROTECTION_FAILED;
        goto cleanup;
    }

    apply_status = xb_macho_apply_resolved_bind_batch(
        (uint8_t *)root_image->allocation, root_image->allocation_size,
        segments, root_image->segment_count,
        resolved_intents, resolved_addresses, bind_count);
    if (!xb_root_restore_protections(
            root_image, segments, old_protections, protected_count)) {
        status = XB_MACHO_ROOT_BIND_PROTECTION_FAILED;
        goto cleanup;
    }
    if (apply_status != XB_BIND_APPLY_OK ||
        !FlushInstructionCache(
            GetCurrentProcess(), root_image->allocation,
            root_image->allocation_size)) {
        status = XB_MACHO_ROOT_BIND_APPLY_FAILED;
        goto cleanup;
    }

    root_image->chained_binds_applied = 1;
    status = XB_MACHO_ROOT_BIND_OK;

cleanup:
    if (resolved_addresses != NULL)
        HeapFree(GetProcessHeap(), 0, resolved_addresses);
    if (resolved_intents != NULL)
        HeapFree(GetProcessHeap(), 0, resolved_intents);
    if (intents != NULL)
        HeapFree(GetProcessHeap(), 0, intents);
    return status;
}

xb_macho_root_bind_status xb_macho_bind_root_classic_imports(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const xb_macho_runtime_dependency_mapping_result *dylibs) {
    return xb_macho_bind_root_classic_imports_with_bridges(
        discovery, root_image, dylibs, NULL);
}

xb_macho_root_bind_status xb_macho_bind_root_chained_imports(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_loaded_image *root_image,
    const uint8_t *root_file_bytes,
    size_t root_file_size,
    const xb_macho_runtime_dependency_mapping_result *dylibs) {
    return xb_macho_bind_root_chained_imports_with_bridges(
        discovery, root_image, root_file_bytes, root_file_size, dylibs, NULL);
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
    case XB_MACHO_ROOT_BIND_INVALID_BRIDGE_REGISTRY:
        return "invalid_bridge_registry";
    default: return "unknown";
    }
}
