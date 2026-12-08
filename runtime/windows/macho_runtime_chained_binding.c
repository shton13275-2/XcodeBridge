#define WIN32_LEAN_AND_MEAN
#include "macho_runtime_chained_binding.h"

#include <windows.h>

#include <string.h>

#include "macho_bind_apply.h"
#include "macho_chained_fixups.h"
#include "macho_dylib_metadata.h"

typedef struct xb_chained_bind_buffers {
    xb_chained_fixup_intent *intents;
    xb_bind_resolved_intent *resolved_intents;
    uint64_t *resolved_addresses;
} xb_chained_bind_buffers;

static void xb_chained_bind_free(xb_chained_bind_buffers *buffers) {
    if (buffers == NULL) return;
    if (buffers->resolved_addresses != NULL)
        HeapFree(GetProcessHeap(), 0, buffers->resolved_addresses);
    if (buffers->resolved_intents != NULL)
        HeapFree(GetProcessHeap(), 0, buffers->resolved_intents);
    if (buffers->intents != NULL)
        HeapFree(GetProcessHeap(), 0, buffers->intents);
    memset(buffers, 0, sizeof(*buffers));
}

static int xb_chained_add_signed(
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

static const xb_macho_classic_binding_image *xb_chained_find_image(
    const xb_macho_classic_binding_context *context,
    uint32_t discovery_image_index) {
    size_t i;
    if (context == NULL || context->images == NULL) return NULL;
    for (i = 0u; i < context->image_count; ++i) {
        if (context->images[i].discovery_image_index ==
            discovery_image_index)
            return &context->images[i];
    }
    return NULL;
}

static int xb_chained_build_segments(
    const xb_macho_dylib_runtime_image *runtime_image,
    xb_bind_segment *segments) {
    size_t i;
    if (runtime_image == NULL || segments == NULL ||
        runtime_image->mapped_image.segment_count == 0u ||
        runtime_image->mapped_image.segment_count >
            XB_BIND_APPLY_MAX_SEGMENTS)
        return 0;

    for (i = 0u; i < runtime_image->mapped_image.segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        uint64_t allocation_offset;
        if (segment->vm_address <
            runtime_image->mapped_image.minimum_vm_address)
            return 0;
        allocation_offset = segment->vm_address -
            runtime_image->mapped_image.minimum_vm_address;
        if (allocation_offset > runtime_image->mapped_image.allocation_size ||
            segment->vm_size >
                (uint64_t)runtime_image->mapped_image.allocation_size -
                    allocation_offset)
            return 0;
        segments[i].image_offset = allocation_offset;
        segments[i].size = segment->vm_size;
    }
    return 1;
}

static int xb_chained_apply_resolved(
    xb_macho_dylib_runtime_image *runtime_image,
    const xb_bind_resolved_intent *intents,
    const uint64_t *addresses,
    size_t intent_count) {
    xb_bind_segment segments[XB_BIND_APPLY_MAX_SEGMENTS];
    DWORD old_protections[XB_BIND_APPLY_MAX_SEGMENTS];
    size_t segment_count, i, protected_count = 0u;
    xb_bind_apply_status apply_status;
    int restore_ok = 1;

    if (runtime_image == NULL ||
        runtime_image->mapped_image.allocation == NULL ||
        !xb_chained_build_segments(runtime_image, segments))
        return 0;

    segment_count = runtime_image->mapped_image.segment_count;
    memset(old_protections, 0, sizeof(old_protections));

    /* Validate every destination and final value before changing protection. */
    apply_status = xb_macho_validate_resolved_bind_batch(
        runtime_image->mapped_image.allocation_size,
        segments, segment_count, intents, addresses, intent_count);
    if (apply_status != XB_BIND_APPLY_OK) return 0;

    for (i = 0u; i < segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        uint8_t *address =
            (uint8_t *)runtime_image->mapped_image.allocation +
            (size_t)segments[i].image_offset;

        if (segment->vm_size > (uint64_t)SIZE_MAX ||
            segment->vm_size == 0u ||
            !VirtualProtect(address, (SIZE_T)segment->vm_size,
                            PAGE_READWRITE, &old_protections[i]))
            break;
        ++protected_count;
    }

    if (protected_count != segment_count) {
        while (protected_count > 0u) {
            DWORD ignored;
            size_t index = --protected_count;
            const xb_macho_dylib_segment *segment =
                &runtime_image->mapped_image.segments[index];
            uint8_t *address =
                (uint8_t *)runtime_image->mapped_image.allocation +
                (size_t)segments[index].image_offset;
            if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                                old_protections[index], &ignored))
                restore_ok = 0;
        }
        (void)restore_ok;
        return 0;
    }

    apply_status = xb_macho_apply_resolved_bind_batch(
        (uint8_t *)runtime_image->mapped_image.allocation,
        runtime_image->mapped_image.allocation_size,
        segments, segment_count, intents, addresses, intent_count);

    for (i = segment_count; i > 0u; --i) {
        DWORD ignored;
        size_t index = i - 1u;
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[index];
        uint8_t *address =
            (uint8_t *)runtime_image->mapped_image.allocation +
            (size_t)segments[index].image_offset;
        if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                            old_protections[index], &ignored))
            restore_ok = 0;
    }

    if (apply_status != XB_BIND_APPLY_OK || !restore_ok) return 0;
    return FlushInstructionCache(
        GetCurrentProcess(), runtime_image->mapped_image.allocation,
        runtime_image->mapped_image.allocation_size) != 0;
}

int xb_macho_bind_chained_runtime_image(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void *image_handle) {
    const xb_macho_classic_binding_context *context =
        (const xb_macho_classic_binding_context *)operation_context;
    const xb_macho_classic_binding_image *current;
    xb_macho_dylib_runtime_image *runtime_image;
    xb_chained_segment_layout layouts[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb_chained_fixups_summary summary;
    xb_chained_bind_buffers buffers;
    size_t segment_count, intent_count = 0u, bind_count = 0u, i;
    xb_chained_fixups_status collect_status;
    int result = 0;

    memset(&buffers, 0, sizeof(buffers));
    if (spec == NULL || spec->user_context == NULL) return 0;
    runtime_image = (xb_macho_dylib_runtime_image *)spec->user_context;
    if (image_handle != &runtime_image->mapped_image ||
        runtime_image->mapped_image.allocation == NULL ||
        runtime_image->file_bytes == NULL ||
        runtime_image->file_size == 0u)
        return 0;

    if (runtime_image->validated_plan.chained_fixups_size == 0u) {
        if (runtime_image->validated_plan.chained_fixups_offset != 0u ||
            runtime_image->validated_plan.chained_pointer_count != 0u ||
            runtime_image->validated_plan.chained_bind_count != 0u ||
            runtime_image->validated_plan.chained_rebase_count != 0u)
            return 0;
        runtime_image->chained_binds_applied = 1;
        return 1;
    }
    if (runtime_image->chained_binds_applied) return 1;
    if (!runtime_image->chained_rebases_applied) return 0;

    segment_count = runtime_image->mapped_image.segment_count;
    if (segment_count == 0u ||
        segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS ||
        segment_count != runtime_image->validated_plan.segment_count ||
        runtime_image->validated_plan.chained_pointer_count >
            XB_CHAINED_FIXUPS_MAX_POINTERS ||
        runtime_image->validated_plan.chained_bind_count >
            runtime_image->validated_plan.chained_pointer_count ||
        runtime_image->validated_plan.chained_fixups_offset >
            runtime_image->file_size ||
        runtime_image->validated_plan.chained_fixups_size >
            runtime_image->file_size -
                runtime_image->validated_plan.chained_fixups_offset)
        return 0;

    memset(layouts, 0, sizeof(layouts));
    for (i = 0u; i < segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        layouts[i].vm_address = segment->vm_address;
        layouts[i].vm_size = segment->vm_size;
        layouts[i].file_offset = segment->file_offset;
        layouts[i].file_size = segment->file_size;
    }

    if (runtime_image->validated_plan.chained_pointer_count != 0u) {
        size_t bytes;
        if ((size_t)runtime_image->validated_plan.chained_pointer_count >
            SIZE_MAX / sizeof(*buffers.intents))
            goto cleanup;
        bytes = (size_t)runtime_image->validated_plan.chained_pointer_count *
                sizeof(*buffers.intents);
        buffers.intents = (xb_chained_fixup_intent *)HeapAlloc(
            GetProcessHeap(), HEAP_ZERO_MEMORY, bytes);
        if (buffers.intents == NULL) goto cleanup;
    }

    collect_status = xb_macho_collect_chained_fixups(
        runtime_image->file_bytes, runtime_image->file_size,
        runtime_image->validated_plan.chained_fixups_offset,
        runtime_image->validated_plan.chained_fixups_size,
        layouts, segment_count,
        runtime_image->validated_plan.chained_text_vm_address,
        runtime_image->validated_plan.dependency_count,
        buffers.intents,
        runtime_image->validated_plan.chained_pointer_count,
        &intent_count, &summary);
    if (collect_status != XB_CHAINED_FIXUPS_OK ||
        intent_count != runtime_image->validated_plan.chained_pointer_count ||
        summary.pointer_count !=
            runtime_image->validated_plan.chained_pointer_count ||
        summary.bind_count !=
            runtime_image->validated_plan.chained_bind_count ||
        summary.rebase_count !=
            runtime_image->validated_plan.chained_rebase_count ||
        (uint64_t)summary.bind_count + summary.rebase_count !=
            summary.pointer_count)
        goto cleanup;

    if (summary.bind_count == 0u) {
        runtime_image->chained_binds_applied = 1;
        result = 1;
        goto cleanup;
    }

    if (context == NULL || context->images == NULL ||
        image_index >= context->image_count)
        goto cleanup;
    current = &context->images[image_index];
    if (current->runtime_image != runtime_image ||
        current->discovery_image == NULL ||
        current->discovery_image->dependency_count !=
            runtime_image->validated_plan.dependency_count ||
        current->discovery_image->dependency_count >
            XB_DYLIB_METADATA_MAX_DEPENDENCIES)
        goto cleanup;

    if ((size_t)summary.bind_count >
            SIZE_MAX / sizeof(*buffers.resolved_intents) ||
        (size_t)summary.bind_count >
            SIZE_MAX / sizeof(*buffers.resolved_addresses))
        goto cleanup;
    buffers.resolved_intents = (xb_bind_resolved_intent *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY,
        (size_t)summary.bind_count * sizeof(*buffers.resolved_intents));
    buffers.resolved_addresses = (uint64_t *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY,
        (size_t)summary.bind_count * sizeof(*buffers.resolved_addresses));
    if (buffers.resolved_intents == NULL ||
        buffers.resolved_addresses == NULL)
        goto cleanup;

    for (i = 0u; i < intent_count; ++i) {
        const xb_chained_fixup_intent *intent = &buffers.intents[i];
        const xb_macho_classic_binding_image *target;
        const char *symbol_name;
        uint64_t symbol_address, base_with_import_addend;
        uint64_t name_offset = intent->symbol_name_file_offset;
        int symbol_status;

        if (intent->kind != (uint8_t)XB_CHAINED_FIXUP_BIND) continue;
        if ((size_t)intent->segment_index >= segment_count ||
            intent->symbol_name_length == 0u ||
            name_offset >= runtime_image->file_size ||
            (uint64_t)intent->symbol_name_length >=
                (uint64_t)runtime_image->file_size - name_offset ||
            runtime_image->file_bytes[
                (size_t)(name_offset + intent->symbol_name_length)] != 0u ||
            memchr(runtime_image->file_bytes + (size_t)name_offset, 0,
                   intent->symbol_name_length) != NULL)
            goto cleanup;

        symbol_name = (const char *)(
            runtime_image->file_bytes + (size_t)name_offset);
        if (intent->library_ordinal == 0) {
            target = current;
        } else if (intent->library_ordinal > 0 &&
                   (size_t)intent->library_ordinal <=
                       current->discovery_image->dependency_count) {
            const xb_macho_runtime_discovered_dependency *dependency =
                &current->discovery_image->dependencies[
                    (size_t)intent->library_ordinal - 1u];
            if (dependency->state !=
                    XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED ||
                dependency->resolved_image_index ==
                    current->discovery_image_index)
                goto cleanup;
            target = xb_chained_find_image(
                context, dependency->resolved_image_index);
        } else {
            goto cleanup;
        }

        if (target == NULL || target->runtime_image == NULL ||
            target->runtime_image->mapped_image.allocation == NULL)
            goto cleanup;
        symbol_status = xb_macho_find_runtime_export(
            target->runtime_image, symbol_name, &symbol_address);
        if (symbol_status != 1 ||
            xb_macho_select_import_bridge(
                context->bridge_registry, symbol_name, symbol_address,
                &symbol_address, NULL) != XB_MACHO_IMPORT_BRIDGE_OK ||
            !xb_chained_add_signed(
                symbol_address, intent->import_addend,
                &base_with_import_addend))
            goto cleanup;

        buffers.resolved_intents[bind_count].segment_index =
            intent->segment_index;
        buffers.resolved_intents[bind_count].segment_offset =
            intent->segment_offset;
        buffers.resolved_intents[bind_count].addend =
            intent->pointer_addend;
        buffers.resolved_addresses[bind_count] = base_with_import_addend;
        ++bind_count;
    }

    if (bind_count != (size_t)summary.bind_count)
        goto cleanup;
    if (!xb_chained_apply_resolved(
            runtime_image, buffers.resolved_intents,
            buffers.resolved_addresses, bind_count))
        goto cleanup;

    runtime_image->chained_binds_applied = 1;
    result = 1;

cleanup:
    xb_chained_bind_free(&buffers);
    return result;
}
