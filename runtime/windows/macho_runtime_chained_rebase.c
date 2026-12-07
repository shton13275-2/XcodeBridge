#define WIN32_LEAN_AND_MEAN
#include "macho_runtime_chained_rebase.h"

#include <windows.h>

#include <string.h>

#include "macho_chained_fixups.h"

typedef struct xb_chained_rebase_write {
    uint8_t *destination;
    uint64_t value;
} xb_chained_rebase_write;

static void xb_chained_release_buffers(
    xb_chained_fixup_intent *intents,
    xb_chained_rebase_write *writes) {
    if (writes != NULL) HeapFree(GetProcessHeap(), 0, writes);
    if (intents != NULL) HeapFree(GetProcessHeap(), 0, intents);
}

int xb_macho_apply_chained_rebases(
    xb_macho_dylib_runtime_image *runtime_image) {
    xb_chained_segment_layout layouts[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb_chained_fixups_summary summary;
    xb_chained_fixup_intent *intents = NULL;
    xb_chained_rebase_write *writes = NULL;
    DWORD old_protections[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    size_t segment_count, intent_count = 0u, write_count = 0u, i;
    size_t protected_count = 0u;
    int restore_ok = 1;
    int result = 0;
    xb_chained_fixups_status status;
    size_t allocation_bytes;

    if (runtime_image == NULL ||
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
        runtime_image->chained_rebases_applied = 1;
        return 1;
    }

    if (runtime_image->chained_rebases_applied)
        return 1;

    if ((uint64_t)runtime_image->validated_plan.chained_bind_count +
            runtime_image->validated_plan.chained_rebase_count !=
        runtime_image->validated_plan.chained_pointer_count)
        return 0;

    segment_count = runtime_image->mapped_image.segment_count;
    if (segment_count == 0u ||
        segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS ||
        runtime_image->validated_plan.segment_count != segment_count ||
        runtime_image->validated_plan.chained_pointer_count >
            XB_CHAINED_FIXUPS_MAX_POINTERS ||
        runtime_image->validated_plan.chained_fixups_offset >
            runtime_image->file_size ||
        runtime_image->validated_plan.chained_fixups_size >
            runtime_image->file_size -
                runtime_image->validated_plan.chained_fixups_offset)
        return 0;

    memset(layouts, 0, sizeof(layouts));
    memset(old_protections, 0, sizeof(old_protections));
    for (i = 0u; i < segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        layouts[i].vm_address = segment->vm_address;
        layouts[i].vm_size = segment->vm_size;
        layouts[i].file_offset = segment->file_offset;
        layouts[i].file_size = segment->file_size;
    }

    if (runtime_image->validated_plan.chained_rebase_count == 0u) {
        runtime_image->chained_rebases_applied = 1;
        return 1;
    }
    if ((size_t)runtime_image->validated_plan.chained_pointer_count >
        SIZE_MAX / sizeof(*intents))
        return 0;
    allocation_bytes =
        (size_t)runtime_image->validated_plan.chained_pointer_count *
        sizeof(*intents);
    intents = (xb_chained_fixup_intent *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, allocation_bytes);
    if (intents == NULL) return 0;
    if ((size_t)runtime_image->validated_plan.chained_rebase_count >
        SIZE_MAX / sizeof(*writes))
        goto cleanup;
    allocation_bytes =
        (size_t)runtime_image->validated_plan.chained_rebase_count *
        sizeof(*writes);
    writes = (xb_chained_rebase_write *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, allocation_bytes);
    if (writes == NULL) goto cleanup;

    status = xb_macho_collect_chained_fixups(
        runtime_image->file_bytes, runtime_image->file_size,
        runtime_image->validated_plan.chained_fixups_offset,
        runtime_image->validated_plan.chained_fixups_size,
        layouts, segment_count,
        runtime_image->validated_plan.chained_text_vm_address,
        runtime_image->validated_plan.dependency_count,
        intents, runtime_image->validated_plan.chained_pointer_count,
        &intent_count, &summary);
    if (status != XB_CHAINED_FIXUPS_OK ||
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

    /* Resolve every rebase target and destination before changing protection. */
    for (i = 0u; i < intent_count; ++i) {
        const xb_chained_fixup_intent *intent = &intents[i];
        const xb_macho_dylib_segment *segment;
        uint64_t destination_vm, target_vm, file_offset;
        void *destination, *target;

        if (intent->kind == (uint8_t)XB_CHAINED_FIXUP_BIND)
            continue;
        if (intent->kind != (uint8_t)XB_CHAINED_FIXUP_REBASE ||
            (size_t)intent->segment_index >= segment_count ||
            write_count >=
                runtime_image->validated_plan.chained_rebase_count)
            goto cleanup;
        segment = &runtime_image->mapped_image.segments[
            intent->segment_index];
        if (intent->segment_offset > segment->vm_size ||
            sizeof(uint64_t) > segment->vm_size - intent->segment_offset ||
            intent->segment_offset > segment->file_size ||
            sizeof(uint64_t) > segment->file_size - intent->segment_offset ||
            segment->vm_address > UINT64_MAX - intent->segment_offset ||
            segment->file_offset > UINT64_MAX - intent->segment_offset ||
            runtime_image->validated_plan.chained_text_vm_address >
                UINT64_MAX - intent->target_offset)
            goto cleanup;
        destination_vm = segment->vm_address + intent->segment_offset;
        file_offset = segment->file_offset + intent->segment_offset;
        if (file_offset > runtime_image->file_size ||
            sizeof(uint64_t) > runtime_image->file_size - file_offset)
            goto cleanup;
        target_vm =
            runtime_image->validated_plan.chained_text_vm_address +
            intent->target_offset;
        destination = xb_macho_dylib_vm_address_to_host(
            &runtime_image->mapped_image, destination_vm);
        target = xb_macho_dylib_vm_address_to_host(
            &runtime_image->mapped_image, target_vm);
        if (destination == NULL || target == NULL)
            goto cleanup;
        writes[write_count].destination = (uint8_t *)destination;
        writes[write_count].value = (uint64_t)(uintptr_t)target;
        ++write_count;
    }
    if (write_count !=
        runtime_image->validated_plan.chained_rebase_count)
        goto cleanup;

    /* Every segment is writable/non-executable before the first pointer write. */
    for (i = 0u; i < segment_count; ++i) {
        const xb_macho_dylib_segment *segment =
            &runtime_image->mapped_image.segments[i];
        uint64_t allocation_offset;
        uint8_t *address;

        if (segment->vm_address <
            runtime_image->mapped_image.minimum_vm_address)
            break;
        allocation_offset = segment->vm_address -
            runtime_image->mapped_image.minimum_vm_address;
        if (allocation_offset >
                runtime_image->mapped_image.allocation_size ||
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
        goto cleanup;
    }

    for (i = 0u; i < write_count; ++i)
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

    if (restore_ok &&
        FlushInstructionCache(GetCurrentProcess(),
                              runtime_image->mapped_image.allocation,
                              runtime_image->mapped_image.allocation_size)) {
        runtime_image->chained_rebases_applied = 1;
        result = 1;
    }

cleanup:
    xb_chained_release_buffers(intents, writes);
    return result;
}
