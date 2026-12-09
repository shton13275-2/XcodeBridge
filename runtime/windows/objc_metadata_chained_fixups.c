#include "objc_metadata_reader.h"

#include "macho_chained_fixups.h"

#include <stdlib.h>
#include <string.h>

#define XB9_MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define XB9_CPU_TYPE_X86_64 UINT32_C(0x01000007)
#define XB9_MH_EXECUTE UINT32_C(2)
#define XB9_MH_DYLIB UINT32_C(6)
#define XB9_MH_BUNDLE UINT32_C(8)
#define XB9_LC_SEGMENT_64 UINT32_C(0x19)
#define XB9_LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define XB9_LC_LOAD_WEAK_DYLIB UINT32_C(0x80000018)
#define XB9_LC_REEXPORT_DYLIB UINT32_C(0x8000001F)
#define XB9_LC_LAZY_LOAD_DYLIB UINT32_C(0x00000020)
#define XB9_LC_LOAD_UPWARD_DYLIB UINT32_C(0x80000023)
#define XB9_LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define XB9_MACH_HEADER_SIZE 32u
#define XB9_LOAD_COMMAND_SIZE 8u
#define XB9_SEGMENT_COMMAND_SIZE 72u
#define XB9_SECTION_SIZE 80u
#define XB9_MAX_LOAD_COMMANDS 4096u
#define XB9_MAX_SEGMENTS 128u
#define XB9_MAX_CHAINED_IMAGE_BYTES (512u * 1024u * 1024u)

typedef struct xb9_objc_chained_layout {
    xb_chained_segment_layout segments[XB9_MAX_SEGMENTS];
    char segment_names[XB9_MAX_SEGMENTS][17];
    size_t segment_count;
    size_t dependency_count;
    uint32_t payload_offset;
    uint32_t payload_size;
    uint64_t preferred_base;
    int has_text_segment;
    int has_chained_fixups;
} xb9_objc_chained_layout;

static uint32_t xb9_chained_read_u32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8u) |
           ((uint32_t)bytes[2] << 16u) |
           ((uint32_t)bytes[3] << 24u);
}

static uint64_t xb9_chained_read_u64(const uint8_t *bytes) {
    return (uint64_t)xb9_chained_read_u32(bytes) |
           ((uint64_t)xb9_chained_read_u32(bytes + 4u) << 32u);
}

static void xb9_chained_write_u64(uint8_t *bytes, uint64_t value) {
    size_t index;
    for (index = 0u; index < 8u; ++index)
        bytes[index] = (uint8_t)(value >> (index * 8u));
}

static int xb9_chained_range(
    size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total &&
           length <= (uint64_t)total - offset;
}

static int xb9_chained_name_is(
    const uint8_t name[16], const char *expected) {
    size_t length = strlen(expected);
    if (length > 16u || memcmp(name, expected, length) != 0)
        return 0;
    if (length < 16u && name[length] != 0u)
        return 0;
    return 1;
}

static int xb9_objc_parse_chained_layout(
    const uint8_t *bytes, size_t size,
    xb9_objc_chained_layout *out_layout) {
    uint32_t command_count, command_bytes, file_type;
    size_t cursor, command_end, index;

    if (bytes == NULL || out_layout == NULL ||
        size < XB9_MACH_HEADER_SIZE)
        return 0;
    if (xb9_chained_read_u32(bytes) != XB9_MH_MAGIC_64 ||
        xb9_chained_read_u32(bytes + 4u) != XB9_CPU_TYPE_X86_64)
        return 0;

    file_type = xb9_chained_read_u32(bytes + 12u);
    if (file_type != XB9_MH_EXECUTE &&
        file_type != XB9_MH_DYLIB &&
        file_type != XB9_MH_BUNDLE)
        return 0;

    command_count = xb9_chained_read_u32(bytes + 16u);
    command_bytes = xb9_chained_read_u32(bytes + 20u);
    if (command_count > XB9_MAX_LOAD_COMMANDS ||
        !xb9_chained_range(size, XB9_MACH_HEADER_SIZE, command_bytes))
        return 0;

    memset(out_layout, 0, sizeof(*out_layout));
    cursor = XB9_MACH_HEADER_SIZE;
    command_end = cursor + (size_t)command_bytes;

    for (index = 0u; index < (size_t)command_count; ++index) {
        const uint8_t *command;
        uint32_t command_type, command_size;

        if (cursor > command_end ||
            command_end - cursor < XB9_LOAD_COMMAND_SIZE)
            return 0;
        command = bytes + cursor;
        command_type = xb9_chained_read_u32(command);
        command_size = xb9_chained_read_u32(command + 4u);
        if (command_size < XB9_LOAD_COMMAND_SIZE ||
            (command_size & 3u) != 0u ||
            (size_t)command_size > command_end - cursor)
            return 0;

        if (command_type == XB9_LC_SEGMENT_64) {
            uint32_t section_count;
            uint64_t vm_address, vm_size, file_offset, file_size;
            size_t required_size;
            size_t segment_index;

            if ((size_t)command_size < XB9_SEGMENT_COMMAND_SIZE ||
                out_layout->segment_count >= XB9_MAX_SEGMENTS)
                return 0;
            section_count = xb9_chained_read_u32(command + 64u);
            if ((size_t)section_count >
                (SIZE_MAX - XB9_SEGMENT_COMMAND_SIZE) / XB9_SECTION_SIZE)
                return 0;
            required_size = XB9_SEGMENT_COMMAND_SIZE +
                (size_t)section_count * XB9_SECTION_SIZE;
            if (required_size > (size_t)command_size)
                return 0;

            vm_address = xb9_chained_read_u64(command + 24u);
            vm_size = xb9_chained_read_u64(command + 32u);
            file_offset = xb9_chained_read_u64(command + 40u);
            file_size = xb9_chained_read_u64(command + 48u);
            if (file_size > vm_size ||
                vm_address > UINT64_MAX - vm_size ||
                !xb9_chained_range(size, file_offset, file_size))
                return 0;

            segment_index = out_layout->segment_count++;
            out_layout->segments[segment_index].vm_address = vm_address;
            out_layout->segments[segment_index].vm_size = vm_size;
            out_layout->segments[segment_index].file_offset = file_offset;
            out_layout->segments[segment_index].file_size = file_size;
            memcpy(out_layout->segment_names[segment_index],
                   command + 8u, 16u);
            out_layout->segment_names[segment_index][16] = '\0';

            if (xb9_chained_name_is(command + 8u, "__TEXT")) {
                if (out_layout->has_text_segment)
                    return 0;
                out_layout->preferred_base = vm_address;
                out_layout->has_text_segment = 1;
            }
        } else if (command_type == XB9_LC_DYLD_CHAINED_FIXUPS) {
            if ((size_t)command_size < 16u ||
                out_layout->has_chained_fixups)
                return 0;
            out_layout->payload_offset =
                xb9_chained_read_u32(command + 8u);
            out_layout->payload_size =
                xb9_chained_read_u32(command + 12u);
            if (out_layout->payload_size == 0u ||
                !xb9_chained_range(size, out_layout->payload_offset,
                                   out_layout->payload_size))
                return 0;
            out_layout->has_chained_fixups = 1;
        } else if (command_type == XB9_LC_LOAD_DYLIB ||
                   command_type == XB9_LC_LOAD_WEAK_DYLIB ||
                   command_type == XB9_LC_REEXPORT_DYLIB ||
                   command_type == XB9_LC_LAZY_LOAD_DYLIB ||
                   command_type == XB9_LC_LOAD_UPWARD_DYLIB) {
            uint32_t name_offset;
            if ((size_t)command_size < 24u)
                return 0;
            name_offset = xb9_chained_read_u32(command + 8u);
            if (name_offset < 24u || name_offset >= command_size ||
                memchr(command + name_offset, 0,
                       (size_t)command_size - (size_t)name_offset) == NULL)
                return 0;
            if (out_layout->dependency_count == SIZE_MAX)
                return 0;
            ++out_layout->dependency_count;
        }

        cursor += (size_t)command_size;
    }

    return cursor == command_end;
}

static int xb9_objc_vm_to_file(
    const xb9_objc_chained_layout *layout,
    uint64_t vm_address,
    size_t minimum_size,
    size_t *out_segment_index,
    uint64_t *out_segment_offset,
    size_t *out_file_offset) {
    size_t index, matches = 0u;
    size_t selected_segment = 0u, selected_file = 0u;
    uint64_t selected_delta = 0u;

    for (index = 0u; index < layout->segment_count; ++index) {
        const xb_chained_segment_layout *segment = &layout->segments[index];
        uint64_t delta, available, file_position;

        if (vm_address < segment->vm_address)
            continue;
        delta = vm_address - segment->vm_address;
        if (delta > segment->file_size)
            continue;
        available = segment->file_size - delta;
        if ((uint64_t)minimum_size > available ||
            segment->file_offset > UINT64_MAX - delta)
            continue;
        file_position = segment->file_offset + delta;
        if (file_position > (uint64_t)SIZE_MAX ||
            !xb9_chained_range(SIZE_MAX, file_position, minimum_size))
            continue;

        selected_segment = index;
        selected_delta = delta;
        selected_file = (size_t)file_position;
        ++matches;
    }

    if (matches != 1u)
        return 0;
    *out_segment_index = selected_segment;
    *out_segment_offset = selected_delta;
    *out_file_offset = selected_file;
    return 1;
}

static const xb_chained_fixup_intent *xb9_objc_find_bind_intent(
    const xb_chained_fixup_intent *intents,
    size_t intent_count,
    size_t segment_index,
    uint64_t segment_offset) {
    size_t index;
    for (index = 0u; index < intent_count; ++index) {
        if (intents[index].kind == (uint8_t)XB_CHAINED_FIXUP_BIND &&
            intents[index].segment_index == (uint32_t)segment_index &&
            intents[index].segment_offset == segment_offset)
            return &intents[index];
    }
    return NULL;
}

static int xb9_objc_copy_import_symbol(
    const uint8_t *bytes, size_t size,
    const xb_chained_fixup_intent *intent,
    char destination[XB9_OBJC_METADATA_NAME_CAPACITY]) {
    uint64_t offset = intent->symbol_name_file_offset;
    size_t length = (size_t)intent->symbol_name_length;

    if (length == 0u || length >= XB9_OBJC_METADATA_NAME_CAPACITY ||
        !xb9_chained_range(size, offset, (uint64_t)length + 1u) ||
        bytes[(size_t)(offset + length)] != 0u ||
        memchr(bytes + (size_t)offset, 0, length) != NULL)
        return 0;
    memcpy(destination, bytes + (size_t)offset, length);
    destination[length] = '\0';
    return 1;
}

static xb9_objc_metadata_status xb9_objc_apply_metadata_fixups(
    const uint8_t *slice_bytes, size_t slice_size,
    const xb9_objc_chained_layout *layout,
    xb9_objc_metadata_class *classes, size_t class_count,
    xb9_objc_metadata_method *methods, size_t method_count,
    const xb_chained_fixup_intent *intents, size_t intent_count) {
    size_t index;

    /* A bound superclass is meaningful metadata, but not a host pointer.
     * Preserve the import identity for a later image/dependency resolver. */
    for (index = 0u; index < class_count; ++index) {
        size_t segment_index, file_offset;
        uint64_t segment_offset, superclass_field_vm;
        const xb_chained_fixup_intent *intent;
        xb9_objc_metadata_class *class_record = &classes[index];

        if (class_record->class_vm_address > UINT64_MAX - 8u)
            return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        superclass_field_vm = class_record->class_vm_address + 8u;
        if (!xb9_objc_vm_to_file(layout, superclass_field_vm,
                                 sizeof(uint64_t), &segment_index,
                                 &segment_offset, &file_offset))
            return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        (void)file_offset;
        intent = xb9_objc_find_bind_intent(
            intents, intent_count, segment_index, segment_offset);
        if (intent == NULL)
            continue;
        if (!xb9_objc_copy_import_symbol(
                slice_bytes, slice_size, intent,
                class_record->superclass_import_symbol))
            return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        class_record->superclass_is_bound = 1u;
        class_record->superclass_library_ordinal =
            intent->library_ordinal;
        class_record->superclass_import_addend = intent->import_addend;
        class_record->superclass_vm_address = 0u;
    }

    /* An absolute method's selector, types, and IMP are pointer fields.
     * We currently support same-image rebases there, not import binds. */
    for (index = 0u; index < method_count; ++index) {
        xb9_objc_metadata_method *method = &methods[index];
        uint64_t field_vm[3];
        size_t field_index;
        if (method->relative_entry)
            continue;
        if (method->entry_vm_address > UINT64_MAX - 16u)
            return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        field_vm[0] = method->entry_vm_address;
        field_vm[1] = method->entry_vm_address + 8u;
        field_vm[2] = method->entry_vm_address + 16u;
        for (field_index = 0u; field_index < 3u; ++field_index) {
            size_t segment_index, file_offset;
            uint64_t segment_offset;
            if (!xb9_objc_vm_to_file(
                    layout, field_vm[field_index], sizeof(uint64_t),
                    &segment_index, &segment_offset, &file_offset))
                return XB9_OBJC_METADATA_MALFORMED_IMAGE;
            (void)file_offset;
            if (xb9_objc_find_bind_intent(
                    intents, intent_count, segment_index, segment_offset)
                != NULL)
                return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
        }
    }
    return XB9_OBJC_METADATA_OK;
}

xb9_objc_metadata_status xb9_objc_metadata_inspect_macho_with_chained_fixups(
    const uint8_t *slice_bytes, size_t slice_size,
    xb9_objc_metadata_class *classes, size_t class_capacity,
    size_t *class_count, xb9_objc_metadata_method *methods,
    size_t method_capacity, size_t *method_count) {
    xb9_objc_chained_layout layout;
    xb_chained_fixups_summary summary;
    xb_chained_fixup_intent *intents = NULL;
    xb9_objc_metadata_class *staged_classes = NULL;
    xb9_objc_metadata_method *staged_methods = NULL;
    uint8_t *scratch = NULL;
    size_t intent_count = 0u, index;
    xb_chained_fixups_status fixup_status;
    xb9_objc_metadata_status metadata_status;

    if (class_count == NULL || method_count == NULL)
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    *class_count = 0u;
    *method_count = 0u;
    if (slice_bytes == NULL ||
        (class_capacity != 0u && classes == NULL) ||
        (method_capacity != 0u && methods == NULL))
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    if (class_capacity > XB9_OBJC_METADATA_MAX_CLASSES ||
        method_capacity > XB9_OBJC_METADATA_MAX_METHODS ||
        slice_size > XB9_MAX_CHAINED_IMAGE_BYTES)
        return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
    if (!xb9_objc_parse_chained_layout(slice_bytes, slice_size, &layout))
        return XB9_OBJC_METADATA_MALFORMED_IMAGE;

    if (!layout.has_chained_fixups) {
        return xb9_objc_metadata_inspect_macho(
            slice_bytes, slice_size, classes, class_capacity, class_count,
            methods, method_capacity, method_count);
    }
    if (!layout.has_text_segment || layout.segment_count == 0u ||
        layout.segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS)
        return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;

    memset(&summary, 0, sizeof(summary));
    fixup_status = xb_macho_validate_chained_fixups(
        slice_bytes, slice_size, layout.payload_offset, layout.payload_size,
        layout.segments, layout.segment_count, layout.preferred_base,
        layout.dependency_count, &summary);
    if (fixup_status == XB_CHAINED_FIXUPS_UNSUPPORTED)
        return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
    if (fixup_status == XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED)
        return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
    if (fixup_status != XB_CHAINED_FIXUPS_OK)
        return XB9_OBJC_METADATA_MALFORMED_IMAGE;

    if (summary.pointer_count != 0u) {
        if ((size_t)summary.pointer_count >
            SIZE_MAX / sizeof(*intents))
            return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
        intents = (xb_chained_fixup_intent *)calloc(
            (size_t)summary.pointer_count, sizeof(*intents));
        if (intents == NULL)
            return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
    }
    fixup_status = xb_macho_collect_chained_fixups(
        slice_bytes, slice_size, layout.payload_offset, layout.payload_size,
        layout.segments, layout.segment_count, layout.preferred_base,
        layout.dependency_count, intents, (size_t)summary.pointer_count,
        &intent_count, &summary);
    if (fixup_status != XB_CHAINED_FIXUPS_OK ||
        intent_count != (size_t)summary.pointer_count) {
        free(intents);
        return fixup_status == XB_CHAINED_FIXUPS_UNSUPPORTED
            ? XB9_OBJC_METADATA_UNSUPPORTED_FORMAT
            : fixup_status == XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED
                ? XB9_OBJC_METADATA_CAPACITY_EXCEEDED
                : XB9_OBJC_METADATA_MALFORMED_IMAGE;
    }

    scratch = (uint8_t *)malloc(slice_size);
    staged_classes = (xb9_objc_metadata_class *)calloc(
        class_capacity == 0u ? 1u : class_capacity,
        sizeof(*staged_classes));
    staged_methods = (xb9_objc_metadata_method *)calloc(
        method_capacity == 0u ? 1u : method_capacity,
        sizeof(*staged_methods));
    if (scratch == NULL || staged_classes == NULL || staged_methods == NULL) {
        free(scratch);
        free(staged_classes);
        free(staged_methods);
        free(intents);
        return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
    }
    memcpy(scratch, slice_bytes, slice_size);

    /* Decode only validated same-image rebases into a private byte overlay.
     * Bind records stay encoded and are interpreted symbolically where known. */
    for (index = 0u; index < intent_count; ++index) {
        const xb_chained_fixup_intent *intent = &intents[index];
        const xb_chained_segment_layout *segment;
        uint64_t file_offset, target_vm;

        if (intent->kind == (uint8_t)XB_CHAINED_FIXUP_BIND)
            continue;
        if (intent->kind != (uint8_t)XB_CHAINED_FIXUP_REBASE ||
            (size_t)intent->segment_index >= layout.segment_count) {
            metadata_status = XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
            goto cleanup;
        }
        segment = &layout.segments[intent->segment_index];
        if (intent->segment_offset > segment->file_size ||
            sizeof(uint64_t) >
                segment->file_size - intent->segment_offset ||
            segment->file_offset > UINT64_MAX - intent->segment_offset ||
            layout.preferred_base > UINT64_MAX - intent->target_offset) {
            metadata_status = XB9_OBJC_METADATA_MALFORMED_IMAGE;
            goto cleanup;
        }
        file_offset = segment->file_offset + intent->segment_offset;
        target_vm = layout.preferred_base + intent->target_offset;
        if (!xb9_chained_range(slice_size, file_offset, sizeof(uint64_t)) ||
            file_offset > (uint64_t)SIZE_MAX) {
            metadata_status = XB9_OBJC_METADATA_MALFORMED_IMAGE;
            goto cleanup;
        }
        xb9_chained_write_u64(scratch + (size_t)file_offset, target_vm);
    }

    metadata_status = xb9_objc_metadata_inspect_macho(
        scratch, slice_size, staged_classes, class_capacity,
        class_count, staged_methods, method_capacity, method_count);
    if (metadata_status != XB9_OBJC_METADATA_OK)
        goto cleanup;

    metadata_status = xb9_objc_apply_metadata_fixups(
        slice_bytes, slice_size, &layout, staged_classes, *class_count,
        staged_methods, *method_count, intents, intent_count);
    if (metadata_status != XB9_OBJC_METADATA_OK)
        goto cleanup;

    if (*class_count != 0u)
        memcpy(classes, staged_classes,
               *class_count * sizeof(*staged_classes));
    if (*method_count != 0u)
        memcpy(methods, staged_methods,
               *method_count * sizeof(*staged_methods));

cleanup:
    if (metadata_status != XB9_OBJC_METADATA_OK) {
        *class_count = 0u;
        *method_count = 0u;
    }
    free(scratch);
    free(staged_classes);
    free(staged_methods);
    free(intents);
    return metadata_status;
}
