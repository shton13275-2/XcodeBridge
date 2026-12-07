#define WIN32_LEAN_AND_MEAN
#include "macho_runtime_classic_rebase.h"

#include <windows.h>

#include <string.h>

#include "macho_rebase_stream.h"

typedef struct xb_runtime_rebase_write {
    uint8_t *destination;
    uint64_t value;
} xb_runtime_rebase_write;

int xb_macho_apply_classic_rebases(
    xb_macho_dylib_runtime_image *runtime_image) {
    xb_rebase_segment_layout layouts[XB_REBASE_MAX_SEGMENTS];
    xb_rebase_intent intents[XB_REBASE_MAX_INTENTS];
    xb_runtime_rebase_write writes[XB_REBASE_MAX_INTENTS];
    DWORD old_protections[XB_REBASE_MAX_SEGMENTS];
    size_t intent_count = 0u;
    size_t segment_count, i;
    size_t protected_count = 0u;
    int restore_ok = 1;
    xb_rebase_status status;

    if (runtime_image == NULL ||
        runtime_image->mapped_image.allocation == NULL ||
        runtime_image->file_bytes == NULL ||
        runtime_image->file_size == 0u)
        return 0;
    if (runtime_image->validated_plan.rebase_stream_size == 0u)
        return runtime_image->validated_plan.rebase_stream_offset == 0u;

    segment_count = runtime_image->mapped_image.segment_count;
    if (segment_count == 0u || segment_count > XB_REBASE_MAX_SEGMENTS ||
        runtime_image->validated_plan.segment_count != segment_count ||
        runtime_image->validated_plan.rebase_stream_offset >
            runtime_image->file_size ||
        runtime_image->validated_plan.rebase_stream_size >
            runtime_image->file_size -
                runtime_image->validated_plan.rebase_stream_offset)
        return 0;

    for (i = 0u; i < segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        layouts[i].vm_size = segment->vm_size;
        layouts[i].file_size = segment->file_size;
    }
    status = xb_macho_parse_classic_rebase_stream(
        runtime_image->file_bytes +
            runtime_image->validated_plan.rebase_stream_offset,
        runtime_image->validated_plan.rebase_stream_size,
        layouts, segment_count, intents, XB_REBASE_MAX_INTENTS,
        &intent_count);
    if (status != XB_REBASE_OK) return 0;

    memset(writes, 0, sizeof(writes));
    memset(old_protections, 0, sizeof(old_protections));
    for (i = 0u; i < intent_count; ++i) {
        const xb_rebase_intent *intent = &intents[i];
        const xb_macho_dylib_segment *segment;
        uint64_t file_offset, destination_vm, target_vm = 0u;
        void *destination, *target;

        if ((size_t)intent->segment_index >= segment_count) return 0;
        segment = &runtime_image->mapped_image.segments[
            intent->segment_index];
        if (intent->segment_offset > UINT64_MAX - segment->file_offset ||
            intent->segment_offset > UINT64_MAX - segment->vm_address)
            return 0;
        file_offset = segment->file_offset + intent->segment_offset;
        if (file_offset > runtime_image->file_size ||
            sizeof(target_vm) > runtime_image->file_size - file_offset)
            return 0;
        memcpy(&target_vm, runtime_image->file_bytes +
               (size_t)file_offset, sizeof(target_vm));
        if (segment->vm_address > UINT64_MAX - intent->segment_offset)
            return 0;
        destination_vm = segment->vm_address + intent->segment_offset;
        destination = xb_macho_dylib_vm_address_to_host(
            &runtime_image->mapped_image, destination_vm);
        target = xb_macho_dylib_vm_address_to_host(
            &runtime_image->mapped_image, target_vm);
        if (destination == NULL || target == NULL) return 0;
        writes[i].destination = (uint8_t *)destination;
        writes[i].value = (uint64_t)(uintptr_t)target;
    }

    /* All segments must become writable before any staged value is stored. */
    for (i = 0u; i < segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        uint64_t allocation_offset = segment->vm_address -
            runtime_image->mapped_image.minimum_vm_address;
        uint8_t *address;
        if (allocation_offset > runtime_image->mapped_image.allocation_size ||
            segment->vm_size >
                (uint64_t)runtime_image->mapped_image.allocation_size -
                    allocation_offset)
            break;
        address = (uint8_t *)runtime_image->mapped_image.allocation +
                  (size_t)allocation_offset;
        if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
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
            uint64_t allocation_offset = segment->vm_address -
                runtime_image->mapped_image.minimum_vm_address;
            uint8_t *address =
                (uint8_t *)runtime_image->mapped_image.allocation +
                (size_t)allocation_offset;
            if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                                old_protections[index], &ignored))
                restore_ok = 0;
        }
        return 0;
    }

    for (i = 0u; i < intent_count; ++i)
        memcpy(writes[i].destination, &writes[i].value,
               sizeof(writes[i].value));

    for (i = segment_count; i > 0u; --i) {
        DWORD ignored;
        size_t index = i - 1u;
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[index];
        uint64_t allocation_offset = segment->vm_address -
            runtime_image->mapped_image.minimum_vm_address;
        uint8_t *address =
            (uint8_t *)runtime_image->mapped_image.allocation +
            (size_t)allocation_offset;
        if (!VirtualProtect(address, (SIZE_T)segment->vm_size,
                            old_protections[index], &ignored))
            restore_ok = 0;
    }
    if (!restore_ok) return 0;
    return FlushInstructionCache(
        GetCurrentProcess(), runtime_image->mapped_image.allocation,
        runtime_image->mapped_image.allocation_size) != 0;
}
