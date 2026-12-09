#include "objc_selrefs_reader.h"

#include "macho_chained_fixups.h"

#include <stdlib.h>
#include <string.h>

#define XB9_SELREF_MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define XB9_SELREF_CPU_X86_64 UINT32_C(0x01000007)
#define XB9_SELREF_MH_EXECUTE UINT32_C(2)
#define XB9_SELREF_MH_DYLIB UINT32_C(6)
#define XB9_SELREF_MH_BUNDLE UINT32_C(8)
#define XB9_SELREF_LC_SEGMENT_64 UINT32_C(0x19)
#define XB9_SELREF_LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define XB9_SELREF_LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define XB9_SELREF_LC_LOAD_WEAK_DYLIB UINT32_C(0x80000018)
#define XB9_SELREF_LC_REEXPORT_DYLIB UINT32_C(0x8000001F)
#define XB9_SELREF_LC_LAZY_LOAD_DYLIB UINT32_C(0x00000020)
#define XB9_SELREF_LC_LOAD_UPWARD_DYLIB UINT32_C(0x80000023)
#define XB9_SELREF_S_ZEROFILL UINT32_C(0x1)
#define XB9_SELREF_S_GB_ZEROFILL UINT32_C(0xC)
#define XB9_SELREF_S_THREAD_LOCAL_ZEROFILL UINT32_C(0x12)
#define XB9_SELREF_MAX_COMMANDS 4096u
#define XB9_SELREF_MAX_SEGMENTS 128u
#define XB9_SELREF_MAX_SECTIONS 512u
#define XB9_SELREF_MAX_IMAGE_BYTES (512u * 1024u * 1024u)
#define XB9_SELREF_HEADER_SIZE 32u
#define XB9_SELREF_COMMAND_SIZE 8u
#define XB9_SELREF_SEGMENT_SIZE 72u
#define XB9_SELREF_SECTION_SIZE 80u

typedef struct xb9_selref_segment {
    uint64_t vm_address;
    uint64_t vm_size;
    uint64_t file_offset;
    uint64_t file_size;
} xb9_selref_segment;

typedef struct xb9_selref_section {
    char name[17];
    uint64_t vm_address;
    uint64_t size;
    uint32_t file_offset;
    uint32_t flags;
} xb9_selref_section;

typedef struct xb9_selref_layout {
    xb9_selref_segment segments[XB9_SELREF_MAX_SEGMENTS];
    xb9_selref_section sections[XB9_SELREF_MAX_SECTIONS];
    size_t segment_count;
    size_t section_count;
    size_t dependency_count;
    uint32_t fixups_offset;
    uint32_t fixups_size;
    uint64_t preferred_base;
    int has_text;
    int has_fixups;
} xb9_selref_layout;

static uint32_t xb9_selref_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) |
           ((uint32_t)p[2] << 16u) | ((uint32_t)p[3] << 24u);
}

static uint64_t xb9_selref_u64(const uint8_t *p) {
    return (uint64_t)xb9_selref_u32(p) |
           ((uint64_t)xb9_selref_u32(p + 4u) << 32u);
}

static int xb9_selref_range(size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total &&
           length <= (uint64_t)total - offset;
}

static int xb9_selref_name_is(const uint8_t *raw, const char *expected) {
    size_t length = strlen(expected);
    return length <= 16u &&
           memcmp(raw, expected, length) == 0 &&
           (length == 16u || raw[length] == 0u);
}

static int xb9_selref_parse_layout(
    const uint8_t *bytes, size_t size, xb9_selref_layout *layout) {
    uint32_t command_count, command_bytes, file_type;
    size_t cursor, command_end, command_index;

    if (bytes == NULL || layout == NULL || size < XB9_SELREF_HEADER_SIZE ||
        size > XB9_SELREF_MAX_IMAGE_BYTES)
        return 0;
    if (xb9_selref_u32(bytes) != XB9_SELREF_MH_MAGIC_64 ||
        xb9_selref_u32(bytes + 4u) != XB9_SELREF_CPU_X86_64)
        return 0;
    file_type = xb9_selref_u32(bytes + 12u);
    if (file_type != XB9_SELREF_MH_EXECUTE &&
        file_type != XB9_SELREF_MH_DYLIB &&
        file_type != XB9_SELREF_MH_BUNDLE)
        return 0;
    command_count = xb9_selref_u32(bytes + 16u);
    command_bytes = xb9_selref_u32(bytes + 20u);
    if (command_count > XB9_SELREF_MAX_COMMANDS ||
        !xb9_selref_range(size, XB9_SELREF_HEADER_SIZE, command_bytes))
        return 0;

    memset(layout, 0, sizeof(*layout));
    cursor = XB9_SELREF_HEADER_SIZE;
    command_end = cursor + (size_t)command_bytes;
    for (command_index = 0u; command_index < command_count; ++command_index) {
        const uint8_t *command;
        uint32_t command_type, command_size;
        if (cursor > command_end ||
            command_end - cursor < XB9_SELREF_COMMAND_SIZE)
            return 0;
        command = bytes + cursor;
        command_type = xb9_selref_u32(command);
        command_size = xb9_selref_u32(command + 4u);
        if (command_size < XB9_SELREF_COMMAND_SIZE ||
            (command_size & 3u) != 0u ||
            (size_t)command_size > command_end - cursor)
            return 0;

        if (command_type == XB9_SELREF_LC_SEGMENT_64) {
            uint32_t section_count;
            uint64_t vm_address, vm_size, file_offset, file_size;
            size_t required, segment_index, section_index;
            if (command_size < XB9_SELREF_SEGMENT_SIZE ||
                layout->segment_count >= XB9_SELREF_MAX_SEGMENTS)
                return 0;
            section_count = xb9_selref_u32(command + 64u);
            if ((size_t)section_count >
                (SIZE_MAX - XB9_SELREF_SEGMENT_SIZE) / XB9_SELREF_SECTION_SIZE)
                return 0;
            required = XB9_SELREF_SEGMENT_SIZE +
                       (size_t)section_count * XB9_SELREF_SECTION_SIZE;
            if (required > command_size ||
                (size_t)section_count >
                    XB9_SELREF_MAX_SECTIONS - layout->section_count)
                return 0;
            vm_address = xb9_selref_u64(command + 24u);
            vm_size = xb9_selref_u64(command + 32u);
            file_offset = xb9_selref_u64(command + 40u);
            file_size = xb9_selref_u64(command + 48u);
            if (file_size > vm_size || vm_address > UINT64_MAX - vm_size ||
                file_offset > UINT64_MAX - file_size ||
                !xb9_selref_range(size, file_offset, file_size))
                return 0;
            segment_index = layout->segment_count++;
            layout->segments[segment_index].vm_address = vm_address;
            layout->segments[segment_index].vm_size = vm_size;
            layout->segments[segment_index].file_offset = file_offset;
            layout->segments[segment_index].file_size = file_size;
            if (xb9_selref_name_is(command + 8u, "__TEXT")) {
                if (layout->has_text) return 0;
                layout->preferred_base = vm_address;
                layout->has_text = 1;
            }
            for (section_index = 0u; section_index < section_count;
                 ++section_index) {
                const uint8_t *raw = command + XB9_SELREF_SEGMENT_SIZE +
                    section_index * XB9_SELREF_SECTION_SIZE;
                xb9_selref_section *section =
                    &layout->sections[layout->section_count++];
                uint64_t address = xb9_selref_u64(raw + 32u);
                uint64_t section_size = xb9_selref_u64(raw + 40u);
                uint64_t section_end, segment_vm_end, file_end, segment_file_end;
                uint32_t offset = xb9_selref_u32(raw + 48u);
                uint32_t flags = xb9_selref_u32(raw + 64u);
                uint32_t section_type = flags & UINT32_C(0xFF);
                if (address > UINT64_MAX - section_size ||
                    (uint64_t)offset > UINT64_MAX - section_size)
                    return 0;
                section_end = address + section_size;
                segment_vm_end = vm_address + vm_size;
                file_end = (uint64_t)offset + section_size;
                segment_file_end = file_offset + file_size;
                if (address < vm_address || section_end > segment_vm_end)
                    return 0;
                if (section_type != XB9_SELREF_S_ZEROFILL &&
                    section_type != XB9_SELREF_S_GB_ZEROFILL &&
                    section_type != XB9_SELREF_S_THREAD_LOCAL_ZEROFILL) {
                    if (file_end > (uint64_t)size ||
                        (uint64_t)offset < file_offset ||
                        file_end > segment_file_end)
                        return 0;
                }
                memcpy(section->name, raw, 16u);
                section->name[16] = '\0';
                section->vm_address = address;
                section->size = section_size;
                section->file_offset = offset;
                section->flags = flags;
            }
        } else if (command_type == XB9_SELREF_LC_DYLD_CHAINED_FIXUPS) {
            if (command_size < 16u || layout->has_fixups) return 0;
            layout->fixups_offset = xb9_selref_u32(command + 8u);
            layout->fixups_size = xb9_selref_u32(command + 12u);
            if (layout->fixups_size == 0u ||
                !xb9_selref_range(size, layout->fixups_offset,
                                  layout->fixups_size))
                return 0;
            layout->has_fixups = 1;
        } else if (command_type == XB9_SELREF_LC_LOAD_DYLIB ||
                   command_type == XB9_SELREF_LC_LOAD_WEAK_DYLIB ||
                   command_type == XB9_SELREF_LC_REEXPORT_DYLIB ||
                   command_type == XB9_SELREF_LC_LAZY_LOAD_DYLIB ||
                   command_type == XB9_SELREF_LC_LOAD_UPWARD_DYLIB) {
            uint32_t name_offset;
            if (command_size < 24u) return 0;
            name_offset = xb9_selref_u32(command + 8u);
            if (name_offset < 24u || name_offset >= command_size ||
                memchr(command + name_offset, 0,
                       (size_t)command_size - name_offset) == NULL)
                return 0;
            ++layout->dependency_count;
        }
        cursor += command_size;
    }
    return cursor == command_end && layout->segment_count != 0u;
}

static int xb9_selref_vm_to_file(
    const xb9_selref_layout *layout, uint64_t vm,
    size_t minimum, size_t *out_segment, uint64_t *out_segment_offset,
    size_t *out_file_offset) {
    size_t i, matches = 0u, selected_segment = 0u, selected_file = 0u;
    uint64_t selected_delta = 0u;
    for (i = 0u; i < layout->segment_count; ++i) {
        const xb9_selref_segment *segment = &layout->segments[i];
        uint64_t delta, available, file_position;
        if (vm < segment->vm_address) continue;
        delta = vm - segment->vm_address;
        if (delta > segment->file_size) continue;
        available = segment->file_size - delta;
        if ((uint64_t)minimum > available ||
            segment->file_offset > UINT64_MAX - delta)
            continue;
        file_position = segment->file_offset + delta;
        if (!xb9_selref_range(SIZE_MAX, file_position, minimum) ||
            file_position > (uint64_t)SIZE_MAX)
            continue;
        selected_segment = i;
        selected_delta = delta;
        selected_file = (size_t)file_position;
        ++matches;
    }
    if (matches != 1u) return 0;
    *out_segment = selected_segment;
    *out_segment_offset = selected_delta;
    *out_file_offset = selected_file;
    return 1;
}

static int xb9_selref_read_string(
    const xb9_selref_layout *layout, const uint8_t *bytes, size_t size,
    uint64_t vm, char output[XB9_OBJC_METADATA_NAME_CAPACITY]) {
    size_t segment_index, file_offset, i, limit;
    uint64_t segment_offset;
    const xb9_selref_segment *segment;
    uint64_t available;
    if (vm == 0u || !xb9_selref_vm_to_file(
            layout, vm, 1u, &segment_index, &segment_offset, &file_offset))
        return 0;
    segment = &layout->segments[segment_index];
    available = segment->file_size - segment_offset;
    limit = available < XB9_OBJC_METADATA_NAME_CAPACITY
        ? (size_t)available : XB9_OBJC_METADATA_NAME_CAPACITY;
    if (!xb9_selref_range(size, file_offset, limit)) return 0;
    for (i = 0u; i < limit; ++i) {
        uint8_t ch = bytes[file_offset + i];
        if (ch == 0u) {
            if (i == 0u) return 0;
            output[i] = '\0';
            return 1;
        }
        output[i] = (char)ch;
    }
    output[0] = '\0';
    return 0;
}

static const xb_chained_fixup_intent *xb9_selref_find_intent(
    const xb_chained_fixup_intent *intents, size_t count,
    size_t segment_index, uint64_t segment_offset) {
    size_t i;
    for (i = 0u; i < count; ++i) {
        if (intents[i].segment_index == (uint32_t)segment_index &&
            intents[i].segment_offset == segment_offset)
            return &intents[i];
    }
    return NULL;
}

static int xb9_selref_overlap(
    const void *a, size_t a_size, const void *b, size_t b_size) {
    uintptr_t aa, bb;
    if (a_size == 0u || b_size == 0u) return 0;
    if (a == NULL || b == NULL) return 1;
    aa = (uintptr_t)a;
    bb = (uintptr_t)b;
    if (a_size > UINTPTR_MAX - aa || b_size > UINTPTR_MAX - bb)
        return 1;
    return aa < bb + b_size && bb < aa + a_size;
}

xb9_objc_metadata_status xb9_objc_metadata_inspect_selrefs_macho(
    const uint8_t *slice_bytes, size_t slice_size,
    xb9_objc_metadata_selref *out_selrefs,
    size_t selref_capacity, size_t *out_count) {
    xb9_selref_layout layout;
    xb_chained_fixups_summary summary;
    xb_chained_fixup_intent *intents = NULL;
    xb_chained_segment_layout fixup_segments[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb9_objc_metadata_selref *staged = NULL;
    size_t intent_count = 0u, section_index, total = 0u, i;
    xb_chained_fixups_status fixup_status;
    xb9_objc_metadata_status status = XB9_OBJC_METADATA_OK;

    if (out_count == NULL ||
        selref_capacity > XB9_OBJC_METADATA_MAX_SELREFS ||
        selref_capacity > SIZE_MAX / sizeof(*staged))
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    if (xb9_selref_overlap(
            out_count, sizeof(*out_count), out_selrefs,
            selref_capacity * sizeof(*out_selrefs)) ||
        xb9_selref_overlap(
            out_count, sizeof(*out_count), slice_bytes, slice_size) ||
        xb9_selref_overlap(
            out_selrefs, selref_capacity * sizeof(*out_selrefs),
            slice_bytes, slice_size))
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    *out_count = 0u;
    if (slice_bytes == NULL ||
        (selref_capacity != 0u && out_selrefs == NULL))
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    if (!xb9_selref_parse_layout(slice_bytes, slice_size, &layout))
        return XB9_OBJC_METADATA_MALFORMED_IMAGE;

    memset(&summary, 0, sizeof(summary));
    if (layout.has_fixups) {
        if (!layout.has_text ||
            layout.segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS)
            return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
        for (i = 0u; i < layout.segment_count; ++i) {
            fixup_segments[i].vm_address = layout.segments[i].vm_address;
            fixup_segments[i].vm_size = layout.segments[i].vm_size;
            fixup_segments[i].file_offset = layout.segments[i].file_offset;
            fixup_segments[i].file_size = layout.segments[i].file_size;
        }
        fixup_status = xb_macho_validate_chained_fixups(
            slice_bytes, slice_size, layout.fixups_offset, layout.fixups_size,
            fixup_segments, layout.segment_count, layout.preferred_base,
            layout.dependency_count, &summary);
        if (fixup_status == XB_CHAINED_FIXUPS_UNSUPPORTED)
            return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
        if (fixup_status == XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED)
            return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
        if (fixup_status != XB_CHAINED_FIXUPS_OK)
            return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        if (summary.pointer_count != 0u) {
            intents = (xb_chained_fixup_intent *)calloc(
                (size_t)summary.pointer_count, sizeof(*intents));
            if (intents == NULL)
                return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
        }
        fixup_status = xb_macho_collect_chained_fixups(
            slice_bytes, slice_size, layout.fixups_offset, layout.fixups_size,
            fixup_segments, layout.segment_count, layout.preferred_base,
            layout.dependency_count, intents, (size_t)summary.pointer_count,
            &intent_count, &summary);
        if (fixup_status != XB_CHAINED_FIXUPS_OK ||
            intent_count != (size_t)summary.pointer_count) {
            status = fixup_status == XB_CHAINED_FIXUPS_UNSUPPORTED
                ? XB9_OBJC_METADATA_UNSUPPORTED_FORMAT
                : fixup_status == XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED
                    ? XB9_OBJC_METADATA_CAPACITY_EXCEEDED
                    : XB9_OBJC_METADATA_MALFORMED_IMAGE;
            goto cleanup;
        }
    }

    staged = (xb9_objc_metadata_selref *)calloc(
        XB9_OBJC_METADATA_MAX_SELREFS, sizeof(*staged));
    if (staged == NULL) {
        status = XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
        goto cleanup;
    }

    for (section_index = 0u; section_index < layout.section_count;
         ++section_index) {
        const xb9_selref_section *section = &layout.sections[section_index];
        size_t section_offset, segment_index, entries;
        uint64_t segment_offset;
        uint32_t section_type;
        if (strcmp(section->name, "__objc_selrefs") != 0) continue;
        section_type = section->flags & UINT32_C(0xFF);
        if (section_type == XB9_SELREF_S_ZEROFILL ||
            section_type == XB9_SELREF_S_GB_ZEROFILL ||
            section_type == XB9_SELREF_S_THREAD_LOCAL_ZEROFILL ||
            section->size % sizeof(uint64_t) != 0u ||
            section->size > (uint64_t)SIZE_MAX ||
            !xb9_selref_range(slice_size, section->file_offset, section->size) ||
            !xb9_selref_vm_to_file(
                &layout, section->vm_address, (size_t)section->size,
                &segment_index, &segment_offset, &section_offset) ||
            section_offset != (size_t)section->file_offset) {
            status = XB9_OBJC_METADATA_MALFORMED_IMAGE;
            goto cleanup;
        }
        entries = (size_t)(section->size / sizeof(uint64_t));
        if (entries > XB9_OBJC_METADATA_MAX_SELREFS - total) {
            status = XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
            goto cleanup;
        }
        for (i = 0u; i < entries; ++i) {
            uint64_t slot_vm, slot_offset, selector_vm;
            size_t slot_segment, slot_file, prior;
            const xb_chained_fixup_intent *intent;
            xb9_objc_metadata_selref *record;
            slot_vm = section->vm_address + (uint64_t)i * sizeof(uint64_t);
            if (!xb9_selref_vm_to_file(
                    &layout, slot_vm, sizeof(uint64_t),
                    &slot_segment, &slot_offset, &slot_file)) {
                status = XB9_OBJC_METADATA_MALFORMED_IMAGE;
                goto cleanup;
            }
            intent = xb9_selref_find_intent(
                intents, intent_count, slot_segment, slot_offset);
            if (intent != NULL) {
                if (intent->kind == (uint8_t)XB_CHAINED_FIXUP_BIND) {
                    status = XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
                    goto cleanup;
                }
                if (intent->kind != (uint8_t)XB_CHAINED_FIXUP_REBASE ||
                    layout.preferred_base > UINT64_MAX - intent->target_offset) {
                    status = XB9_OBJC_METADATA_MALFORMED_IMAGE;
                    goto cleanup;
                }
                selector_vm = layout.preferred_base + intent->target_offset;
            } else {
                selector_vm = xb9_selref_u64(slice_bytes + slot_file);
            }
            record = &staged[total];
            if (selector_vm == 0u ||
                !xb9_selref_read_string(
                    &layout, slice_bytes, slice_size, selector_vm,
                    record->selector)) {
                status = XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
                goto cleanup;
            }
            for (prior = 0u; prior < total; ++prior) {
                if (staged[prior].slot_vm_address == slot_vm) {
                    status = XB9_OBJC_METADATA_MALFORMED_IMAGE;
                    goto cleanup;
                }
            }
            record->slot_vm_address = slot_vm;
            record->selector_vm_address = selector_vm;
            ++total;
        }
    }

    if (total > selref_capacity) {
        status = XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
        goto cleanup;
    }
    if (total != 0u)
        memcpy(out_selrefs, staged, total * sizeof(*staged));
    *out_count = total;

cleanup:
    free(intents);
    free(staged);
    return status;
}
