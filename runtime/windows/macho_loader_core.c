#define WIN32_LEAN_AND_MEAN
#include "macho_loader_core.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "macho_bind_stream.h"
#include "macho_chained_fixups.h"

#define XB_MH_MAGIC_64 0xFEEDFACFu
#define XB_MH_EXECUTE 2u
#define XB_CPU_TYPE_X86_64 0x01000007
#define XB_LC_SEGMENT_64 0x19u
#define XB_LC_MAIN 0x80000028u
#define XB_LC_DYLD_INFO_ONLY 0x80000022u
#define XB_LC_DYLD_CHAINED_FIXUPS 0x80000034u
#define XB_LC_LOAD_DYLIB 0x0000000Cu
#define XB_LC_LOAD_WEAK_DYLIB 0x80000018u
#define XB_LC_REEXPORT_DYLIB 0x8000001Fu
#define XB_LC_LAZY_LOAD_DYLIB 0x00000020u
#define XB_LC_LOAD_UPWARD_DYLIB 0x80000023u
#define XB_LC_RPATH 0x8000001Cu
#define XB_REBASE_DONE 0x00u
#define XB_REBASE_SET_TYPE 0x10u
#define XB_REBASE_SET_SEGMENT_OFFSET 0x20u
#define XB_REBASE_DO_IMM_TIMES 0x50u
#define XB_REBASE_DO_ULEB_TIMES 0x60u
#define XB_REBASE_TYPE_POINTER 1u
#define XB_PAGE_SIZE 4096u
#define XB_MACHO_MAX_VM_SPAN (64u * 1024u * 1024u)

#pragma pack(push, 1)
typedef struct xb_mach_header_64 {
    uint32_t magic;
    int32_t cpu_type;
    int32_t cpu_subtype;
    uint32_t file_type;
    uint32_t command_count;
    uint32_t command_bytes;
    uint32_t flags;
    uint32_t reserved;
} xb_mach_header_64;

typedef struct xb_load_command {
    uint32_t command;
    uint32_t command_size;
} xb_load_command;

typedef struct xb_segment_command_64 {
    uint32_t command;
    uint32_t command_size;
    char name[16];
    uint64_t vm_address;
    uint64_t vm_size;
    uint64_t file_offset;
    uint64_t file_size;
    int32_t max_protection;
    int32_t initial_protection;
    uint32_t section_count;
    uint32_t flags;
} xb_segment_command_64;

typedef struct xb_entry_point_command {
    uint32_t command;
    uint32_t command_size;
    uint64_t entry_offset;
    uint64_t stack_size;
} xb_entry_point_command;

typedef struct xb_dyld_info_command {
    uint32_t command;
    uint32_t command_size;
    uint32_t rebase_offset;
    uint32_t rebase_size;
    uint32_t bind_offset;
    uint32_t bind_size;
    uint32_t weak_bind_offset;
    uint32_t weak_bind_size;
    uint32_t lazy_bind_offset;
    uint32_t lazy_bind_size;
    uint32_t export_offset;
    uint32_t export_size;
} xb_dyld_info_command;

typedef struct xb_linkedit_data_command {
    uint32_t command;
    uint32_t command_size;
    uint32_t data_offset;
    uint32_t data_size;
} xb_linkedit_data_command;
#pragma pack(pop)

typedef struct xb_fixup {
    uint64_t vm_address;
    uint64_t target_vm_address;
} xb_fixup;

typedef struct xb_parse_state {
    xb_segment_command_64 segments[XB_MACHO_MAX_SEGMENTS];
    size_t segment_count;
    xb_entry_point_command entry;
    xb_dyld_info_command dyld;
    xb_linkedit_data_command chained_fixups;
    int has_entry;
    int has_dyld;
    int has_chained_fixups;
    size_t dependency_count;
    size_t bind_count;
    xb_bind_intent bind_intents[XB_BIND_MAX_INTENTS];
    uint64_t minimum_vm;
    uint64_t maximum_vm;
    uint64_t entry_vm;
    uint64_t text_vm_address;
    xb_chained_fixups_summary chained_summary;
    xb_fixup fixups[XB_MACHO_MAX_FIXUPS];
    size_t fixup_count;
} xb_parse_state;

static int xb_range(size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total && length <= (uint64_t)total - offset;
}

static int xb_vm_contains(const xb_segment_command_64 *segment,
                          uint64_t address, uint64_t length) {
    return address >= segment->vm_address &&
           address - segment->vm_address <= segment->vm_size &&
           length <= segment->vm_size - (address - segment->vm_address);
}

static int xb_find_vm_segment(const xb_parse_state *state, uint64_t address,
                              uint64_t length, size_t *index) {
    size_t i;
    for (i = 0; i < state->segment_count; ++i) {
        if (xb_vm_contains(&state->segments[i], address, length)) {
            if (index != NULL) *index = i;
            return 1;
        }
    }
    return 0;
}

static int xb_read_uleb(const uint8_t *bytes, size_t length, size_t *cursor,
                        uint64_t *value) {
    uint64_t result = 0;
    unsigned shift = 0;
    while (*cursor < length && shift < 64u) {
        uint8_t byte = bytes[(*cursor)++];
        uint64_t part = (uint64_t)(byte & 0x7fu);
        if (shift == 63u && part > 1u) return 0;
        result |= part << shift;
        if ((byte & 0x80u) == 0u) {
            *value = result;
            return 1;
        }
        shift += 7u;
    }
    return 0;
}

static int xb_add_fixup(const uint8_t *file_bytes, size_t file_size,
                        xb_parse_state *state, size_t segment_index,
                        uint64_t segment_offset) {
    const xb_segment_command_64 *segment = &state->segments[segment_index];
    uint64_t file_offset;
    uint64_t vm_address;
    uint64_t target;
    size_t i;
    size_t target_segment;

    if (state->fixup_count >= XB_MACHO_MAX_FIXUPS ||
        segment_offset > segment->file_size ||
        sizeof(uint64_t) > segment->file_size - segment_offset ||
        segment_offset > UINT64_MAX - segment->file_offset ||
        segment_offset > UINT64_MAX - segment->vm_address) return 0;

    file_offset = segment->file_offset + segment_offset;
    vm_address = segment->vm_address + segment_offset;
    if (!xb_range(file_size, file_offset, sizeof(uint64_t)) ||
        !xb_find_vm_segment(state, vm_address, sizeof(uint64_t), NULL)) return 0;

    for (i = 0; i < state->fixup_count; ++i) {
        if (state->fixups[i].vm_address == vm_address) return 0;
    }

    memcpy(&target, file_bytes + (size_t)file_offset, sizeof(target));
    if (!xb_find_vm_segment(state, target, 1u, &target_segment) ||
        (state->segments[target_segment].initial_protection & 4) == 0) return 0;
    state->fixups[state->fixup_count].vm_address = vm_address;
    state->fixups[state->fixup_count].target_vm_address = target;
    state->fixup_count++;
    return 1;
}

static int xb_parse_rebases(const uint8_t *file_bytes, size_t file_size,
                            xb_parse_state *state) {
    const uint8_t *stream;
    size_t cursor = 0;
    size_t linkedit_index;
    int has_linkedit = 0;
    uint64_t segment_offset = 0;
    size_t segment_index = 0;
    int has_type = 0;
    int has_segment = 0;
    int done = 0;

    if (!state->has_dyld) return 1;
    if (state->dyld.weak_bind_offset || state->dyld.weak_bind_size ||
        state->dyld.lazy_bind_offset || state->dyld.lazy_bind_size ||
        state->dyld.export_offset || state->dyld.export_size)
        return 0;
    if (state->dyld.rebase_size == 0u)
        return state->dyld.rebase_offset == 0u;
    if (!xb_range(file_size, state->dyld.rebase_offset,
                  state->dyld.rebase_size))
        return 0;

    for (linkedit_index = 0; linkedit_index < state->segment_count;
         ++linkedit_index) {
        const xb_segment_command_64 *segment =
            &state->segments[linkedit_index];
        if (memcmp(segment->name, "__LINKEDIT", 10u) == 0) {
            uint64_t relative;
            if (has_linkedit ||
                state->dyld.rebase_offset < segment->file_offset) return 0;
            relative = (uint64_t)state->dyld.rebase_offset -
                       segment->file_offset;
            if (relative > segment->file_size ||
                state->dyld.rebase_size > segment->file_size - relative)
                return 0;
            has_linkedit = 1;
        }
    }
    if (!has_linkedit) return 0;

    stream = file_bytes + state->dyld.rebase_offset;
    while (cursor < state->dyld.rebase_size && !done) {
        uint8_t byte = stream[cursor++];
        uint8_t opcode = byte & 0xf0u;
        uint8_t immediate = byte & 0x0fu;
        uint64_t count;
        uint64_t i;

        switch (opcode) {
        case XB_REBASE_SET_TYPE:
            if (immediate != XB_REBASE_TYPE_POINTER || has_type) return 0;
            has_type = 1;
            break;
        case XB_REBASE_SET_SEGMENT_OFFSET:
            if (!has_type || immediate >= state->segment_count ||
                !xb_read_uleb(stream, state->dyld.rebase_size, &cursor,
                              &segment_offset)) return 0;
            segment_index = immediate;
            has_segment = 1;
            break;
        case XB_REBASE_DO_IMM_TIMES:
            if (!has_type || !has_segment || immediate == 0u) return 0;
            count = immediate;
            for (i = 0; i < count; ++i) {
                if (!xb_add_fixup(file_bytes, file_size, state, segment_index,
                                  segment_offset) ||
                    segment_offset > UINT64_MAX - sizeof(uint64_t)) return 0;
                segment_offset += sizeof(uint64_t);
            }
            break;
        case XB_REBASE_DO_ULEB_TIMES:
            if (!has_type || !has_segment ||
                !xb_read_uleb(stream, state->dyld.rebase_size, &cursor,
                              &count) || count == 0u ||
                count > XB_MACHO_MAX_FIXUPS) return 0;
            for (i = 0; i < count; ++i) {
                if (!xb_add_fixup(file_bytes, file_size, state, segment_index,
                                  segment_offset) ||
                    segment_offset > UINT64_MAX - sizeof(uint64_t)) return 0;
                segment_offset += sizeof(uint64_t);
            }
            break;
        case XB_REBASE_DONE:
            if (immediate != 0u || cursor != state->dyld.rebase_size) return 0;
            done = 1;
            break;
        default:
            return 0;
        }
    }
    return done;
}

static int xb_validate_load_command_string(
    const uint8_t *bytes,
    size_t command_offset,
    uint32_t command_size,
    uint32_t field_offset,
    uint32_t minimum_string_offset) {
    uint32_t string_offset;
    uint32_t i;

    if (bytes == NULL || command_size < minimum_string_offset ||
        command_size < field_offset + sizeof(string_offset))
        return 0;
    memcpy(&string_offset, bytes + command_offset + field_offset,
           sizeof(string_offset));
    if (string_offset < minimum_string_offset ||
        string_offset >= command_size)
        return 0;
    for (i = string_offset; i < command_size; ++i) {
        if (bytes[command_offset + i] == 0u)
            return i != string_offset;
    }
    return 0;
}

static int xb_is_dylib_load_command(uint32_t command) {
    return command == XB_LC_LOAD_DYLIB ||
           command == XB_LC_LOAD_WEAK_DYLIB ||
           command == XB_LC_REEXPORT_DYLIB ||
           command == XB_LC_LAZY_LOAD_DYLIB ||
           command == XB_LC_LOAD_UPWARD_DYLIB;
}

static int xb_parse_classic_binds(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_parse_state *state) {
    uint64_t segment_sizes[XB_MACHO_MAX_SEGMENTS];
    size_t i, linkedit_count = 0u;
    uint64_t bind_offset, bind_size;

    if (file_bytes == NULL || state == NULL) return 0;
    state->bind_count = 0u;
    if (!state->has_dyld) return 1;

    bind_offset = state->dyld.bind_offset;
    bind_size = state->dyld.bind_size;
    if (bind_size == 0u) return bind_offset == 0u;
    if (bind_offset == 0u ||
        !xb_range(file_size, bind_offset, bind_size))
        return 0;

    for (i = 0u; i < state->segment_count; ++i) {
        const xb_segment_command_64 *segment = &state->segments[i];
        if (segment->vm_size == 0u ||
            segment->vm_size > (uint64_t)SIZE_MAX)
            return 0;
        segment_sizes[i] = segment->vm_size;
        if (memcmp(segment->name, "__LINKEDIT", 10u) == 0) {
            uint64_t relative;
            if (++linkedit_count != 1u ||
                bind_offset < segment->file_offset)
                return 0;
            relative = bind_offset - segment->file_offset;
            if (relative > segment->file_size ||
                bind_size > segment->file_size - relative)
                return 0;
        }
    }
    if (linkedit_count != 1u) return 0;

    return xb_macho_parse_classic_bind_stream(
        file_bytes + (size_t)bind_offset,
        (size_t)bind_size,
        state->dependency_count,
        segment_sizes,
        state->segment_count,
        state->bind_intents,
        XB_BIND_MAX_INTENTS,
        &state->bind_count) == XB_BIND_OK;
}

static int xb_ranges_overlap(
    uint64_t left_offset, uint64_t left_size,
    uint64_t right_offset, uint64_t right_size) {
    if (left_size == 0u || right_size == 0u) return 0;
    return left_offset < right_offset + right_size &&
           right_offset < left_offset + left_size;
}

static int xb_validate_chained_fixups(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_parse_state *state) {
    xb_chained_segment_layout layouts[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    const xb_segment_command_64 *linkedit = NULL;
    size_t linkedit_count = 0u, i;
    uint64_t relative;
    xb_chained_fixups_status status;

    if (file_bytes == NULL || state == NULL) return 0;
    if (!state->has_chained_fixups)
        return state->chained_fixups.data_offset == 0u &&
               state->chained_fixups.data_size == 0u;
    if (state->segment_count == 0u ||
        state->segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS ||
        state->chained_fixups.data_offset == 0u ||
        state->chained_fixups.data_size == 0u ||
        !xb_range(file_size, state->chained_fixups.data_offset,
                  state->chained_fixups.data_size))
        return 0;

    memset(layouts, 0, sizeof(layouts));
    for (i = 0u; i < state->segment_count; ++i) {
        const xb_segment_command_64 *segment = &state->segments[i];
        layouts[i].vm_address = segment->vm_address;
        layouts[i].vm_size = segment->vm_size;
        layouts[i].file_offset = segment->file_offset;
        layouts[i].file_size = segment->file_size;
        if (memcmp(segment->name, "__LINKEDIT", 10u) == 0) {
            linkedit = segment;
            ++linkedit_count;
        }
    }
    if (linkedit_count != 1u ||
        state->chained_fixups.data_offset < linkedit->file_offset)
        return 0;
    relative = (uint64_t)state->chained_fixups.data_offset -
               linkedit->file_offset;
    if (relative > linkedit->file_size ||
        state->chained_fixups.data_size > linkedit->file_size - relative)
        return 0;

    if (state->has_dyld &&
        (xb_ranges_overlap(
             state->chained_fixups.data_offset,
             state->chained_fixups.data_size,
             state->dyld.rebase_offset, state->dyld.rebase_size) ||
         xb_ranges_overlap(
             state->chained_fixups.data_offset,
             state->chained_fixups.data_size,
             state->dyld.bind_offset, state->dyld.bind_size) ||
         xb_ranges_overlap(
             state->chained_fixups.data_offset,
             state->chained_fixups.data_size,
             state->dyld.export_offset, state->dyld.export_size)))
        return 0;

    status = xb_macho_validate_chained_fixups(
        file_bytes, file_size,
        state->chained_fixups.data_offset,
        state->chained_fixups.data_size,
        layouts, state->segment_count,
        state->text_vm_address, state->dependency_count,
        &state->chained_summary);
    return status == XB_CHAINED_FIXUPS_OK &&
           state->chained_summary.segment_count == state->segment_count &&
           (uint64_t)state->chained_summary.bind_count +
               state->chained_summary.rebase_count ==
               state->chained_summary.pointer_count;
}

typedef struct xb_chained_root_rebase_write {
    uint8_t *destination;
    uint64_t value;
} xb_chained_root_rebase_write;

static int xb_apply_chained_root_rebases(
    const uint8_t *file_bytes,
    size_t file_size,
    const xb_parse_state *state,
    uint8_t *mapping) {
    xb_chained_segment_layout layouts[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb_chained_fixup_intent *intents = NULL;
    xb_chained_root_rebase_write *writes = NULL;
    size_t intent_count = 0u, write_count = 0u, i;
    size_t intent_bytes, write_bytes;
    int result = 0;
    xb_chained_fixups_summary summary;

    if (file_bytes == NULL || state == NULL || mapping == NULL) return 0;
    if (!state->has_chained_fixups ||
        state->chained_summary.rebase_count == 0u)
        return 1;
    if (state->chained_summary.pointer_count == 0u ||
        (size_t)state->chained_summary.pointer_count >
            SIZE_MAX / sizeof(*intents) ||
        (size_t)state->chained_summary.rebase_count >
            SIZE_MAX / sizeof(*writes))
        return 0;
    intent_bytes =
        (size_t)state->chained_summary.pointer_count * sizeof(*intents);
    write_bytes =
        (size_t)state->chained_summary.rebase_count * sizeof(*writes);
    intents = (xb_chained_fixup_intent *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, intent_bytes);
    writes = (xb_chained_root_rebase_write *)HeapAlloc(
        GetProcessHeap(), HEAP_ZERO_MEMORY, write_bytes);
    if (intents == NULL || writes == NULL) goto cleanup;

    memset(layouts, 0, sizeof(layouts));
    for (i = 0u; i < state->segment_count; ++i) {
        layouts[i].vm_address = state->segments[i].vm_address;
        layouts[i].vm_size = state->segments[i].vm_size;
        layouts[i].file_offset = state->segments[i].file_offset;
        layouts[i].file_size = state->segments[i].file_size;
    }
    if (xb_macho_collect_chained_fixups(
            file_bytes, file_size,
            state->chained_fixups.data_offset,
            state->chained_fixups.data_size,
            layouts, state->segment_count,
            state->text_vm_address, state->dependency_count,
            intents, state->chained_summary.pointer_count,
            &intent_count, &summary) != XB_CHAINED_FIXUPS_OK ||
        intent_count != state->chained_summary.pointer_count ||
        summary.pointer_count != state->chained_summary.pointer_count ||
        summary.bind_count != state->chained_summary.bind_count ||
        summary.rebase_count != state->chained_summary.rebase_count)
        goto cleanup;

    for (i = 0u; i < intent_count; ++i) {
        const xb_chained_fixup_intent *intent = &intents[i];
        const xb_segment_command_64 *segment;
        uint64_t destination_vm, target_vm, destination_offset, target_offset;
        if (intent->kind == (uint8_t)XB_CHAINED_FIXUP_BIND) continue;
        if (intent->kind != (uint8_t)XB_CHAINED_FIXUP_REBASE ||
            (size_t)intent->segment_index >= state->segment_count ||
            write_count >= state->chained_summary.rebase_count)
            goto cleanup;
        segment = &state->segments[intent->segment_index];
        if (intent->segment_offset > segment->vm_size ||
            sizeof(uint64_t) > segment->vm_size - intent->segment_offset ||
            intent->segment_offset > segment->file_size ||
            sizeof(uint64_t) > segment->file_size - intent->segment_offset ||
            segment->vm_address > UINT64_MAX - intent->segment_offset ||
            state->text_vm_address > UINT64_MAX - intent->target_offset)
            goto cleanup;
        destination_vm = segment->vm_address + intent->segment_offset;
        target_vm = state->text_vm_address + intent->target_offset;
        if (!xb_find_vm_segment(
                state, destination_vm, sizeof(uint64_t), NULL) ||
            !xb_find_vm_segment(state, target_vm, 1u, NULL) ||
            destination_vm < state->minimum_vm ||
            target_vm < state->minimum_vm)
            goto cleanup;
        destination_offset = destination_vm - state->minimum_vm;
        target_offset = target_vm - state->minimum_vm;
        if (destination_offset > (uint64_t)SIZE_MAX ||
            target_offset > (uint64_t)SIZE_MAX ||
            destination_offset > state->maximum_vm - state->minimum_vm ||
            sizeof(uint64_t) >
                state->maximum_vm - state->minimum_vm - destination_offset ||
            target_offset >= state->maximum_vm - state->minimum_vm)
            goto cleanup;
        writes[write_count].destination =
            mapping + (size_t)destination_offset;
        writes[write_count].value =
            (uint64_t)(uintptr_t)(mapping + (size_t)target_offset);
        ++write_count;
    }
    if (write_count != state->chained_summary.rebase_count) goto cleanup;
    for (i = 0u; i < write_count; ++i)
        memcpy(writes[i].destination, &writes[i].value,
               sizeof(writes[i].value));
    result = 1;

cleanup:
    if (writes != NULL) HeapFree(GetProcessHeap(), 0, writes);
    if (intents != NULL) HeapFree(GetProcessHeap(), 0, intents);
    return result;
}

static int xb_parse_image(const uint8_t *bytes, size_t size,
                          xb_parse_state *state) {
    xb_mach_header_64 header;
    size_t cursor;
    size_t command_end;
    uint32_t i;
    int saw_text = 0;

    if (size < sizeof(header)) return 0;
    memcpy(&header, bytes, sizeof(header));
    if (header.magic != XB_MH_MAGIC_64 || header.cpu_type != XB_CPU_TYPE_X86_64 ||
        header.file_type != XB_MH_EXECUTE || header.command_count == 0u ||
        header.command_count > 4096u || header.flags != 0u ||
        header.reserved != 0u ||
        !xb_range(size, sizeof(header), header.command_bytes)) return 0;

    cursor = sizeof(header);
    command_end = cursor + header.command_bytes;
    for (i = 0; i < header.command_count; ++i) {
        xb_load_command command;
        if (cursor > command_end || command_end - cursor < sizeof(command))
            return 0;
        memcpy(&command, bytes + cursor, sizeof(command));
        if (command.command_size < sizeof(command) ||
            command.command_size % 4u != 0u ||
            command.command_size > command_end - cursor) return 0;

        if (command.command == XB_LC_SEGMENT_64) {
            xb_segment_command_64 segment;
            size_t j;
            if (command.command_size != sizeof(segment) ||
                state->segment_count >= XB_MACHO_MAX_SEGMENTS) return 0;
            memcpy(&segment, bytes + cursor, sizeof(segment));
            if (segment.section_count != 0u || segment.vm_size == 0u ||
                segment.file_size > segment.vm_size ||
                segment.vm_address % XB_PAGE_SIZE != 0u ||
                segment.vm_size % XB_PAGE_SIZE != 0u ||
                segment.file_offset % XB_PAGE_SIZE != 0u ||
                !xb_range(size, segment.file_offset, segment.file_size) ||
                segment.vm_address > UINT64_MAX - segment.vm_size ||
                segment.initial_protection < 0 ||
                segment.max_protection < 0 ||
                (segment.initial_protection & ~7) != 0 ||
                (segment.max_protection & ~7) != 0 ||
                (segment.initial_protection & ~segment.max_protection) != 0 ||
                (segment.initial_protection & 6) == 6)
                return 0;
            for (j = 0; j < state->segment_count; ++j) {
                const xb_segment_command_64 *prior = &state->segments[j];
                uint64_t prior_end = prior->vm_address + prior->vm_size;
                uint64_t segment_end = segment.vm_address + segment.vm_size;
                if (segment.vm_address < prior_end &&
                    prior->vm_address < segment_end) return 0;
            }
            if (memcmp(segment.name, "__TEXT", 6u) == 0) {
                if (saw_text || (segment.initial_protection & 4) == 0)
                    return 0;
                saw_text = 1;
                state->text_vm_address = segment.vm_address;
            }
            state->segments[state->segment_count++] = segment;
        } else if (command.command == XB_LC_MAIN) {
            if (state->has_entry ||
                command.command_size != sizeof(state->entry)) return 0;
            memcpy(&state->entry, bytes + cursor, sizeof(state->entry));
            if (state->entry.stack_size != 0u) return 0;
            state->has_entry = 1;
        } else if (command.command == XB_LC_DYLD_INFO_ONLY) {
            if (state->has_dyld ||
                command.command_size != sizeof(state->dyld)) return 0;
            memcpy(&state->dyld, bytes + cursor, sizeof(state->dyld));
            state->has_dyld = 1;
        } else if (command.command == XB_LC_DYLD_CHAINED_FIXUPS) {
            if (state->has_chained_fixups ||
                command.command_size != sizeof(state->chained_fixups))
                return 0;
            memcpy(&state->chained_fixups, bytes + cursor,
                   sizeof(state->chained_fixups));
            if (state->chained_fixups.data_offset == 0u ||
                state->chained_fixups.data_size == 0u ||
                !xb_range(size, state->chained_fixups.data_offset,
                          state->chained_fixups.data_size))
                return 0;
            state->has_chained_fixups = 1;
        } else if (xb_is_dylib_load_command(command.command)) {
            if (!xb_validate_load_command_string(
                    bytes, cursor, command.command_size, 8u, 24u) ||
                state->dependency_count >= XB_MACHO_MAX_DEPENDENCIES)
                return 0;
            ++state->dependency_count;
        } else if (command.command == XB_LC_RPATH) {
            if (!xb_validate_load_command_string(
                    bytes, cursor, command.command_size, 8u, 12u))
                return 0;
        } else {
            return 0;
        }
        cursor += command.command_size;
    }

    if (cursor != command_end || state->segment_count == 0u ||
        !state->has_entry || !saw_text) return 0;

    state->minimum_vm = UINT64_MAX;
    state->maximum_vm = 0u;
    for (i = 0; i < state->segment_count; ++i) {
        const xb_segment_command_64 *segment = &state->segments[i];
        uint64_t end = segment->vm_address + segment->vm_size;
        if (segment->vm_address < state->minimum_vm)
            state->minimum_vm = segment->vm_address;
        if (end > state->maximum_vm) state->maximum_vm = end;
    }
    if (state->maximum_vm <= state->minimum_vm ||
        state->maximum_vm - state->minimum_vm > (uint64_t)SIZE_MAX ||
        state->maximum_vm - state->minimum_vm > XB_MACHO_MAX_VM_SPAN)
        return 0;

    {
        int found = 0;
        for (i = 0; i < state->segment_count; ++i) {
            const xb_segment_command_64 *segment = &state->segments[i];
            if (state->entry.entry_offset >= segment->file_offset &&
                state->entry.entry_offset - segment->file_offset <
                    segment->file_size) {
                uint64_t delta = state->entry.entry_offset - segment->file_offset;
                if ((segment->initial_protection & 4) == 0 ||
                    delta >= segment->vm_size ||
                    segment->vm_address > UINT64_MAX - delta) return 0;
                state->entry_vm = segment->vm_address + delta;
                found = 1;
                break;
            }
        }
        if (!found) return 0;
    }

    if (!xb_parse_rebases(bytes, size, state) ||
        !xb_parse_classic_binds(bytes, size, state) ||
        !xb_validate_chained_fixups(bytes, size, state))
        return 0;
    return 1;
}

static DWORD xb_page_protection(int32_t protection) {
    int read = (protection & 1) != 0;
    int write = (protection & 2) != 0;
    int execute = (protection & 4) != 0;
    if (execute) return read ? PAGE_EXECUTE_READ : PAGE_EXECUTE;
    if (write) return PAGE_READWRITE;
    if (read) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

xb_macho_status xb_macho_load_image(const uint8_t *file_bytes,
                                    size_t file_size,
                                    xb_macho_loaded_image *out_image) {
    xb_parse_state state;
    size_t span;
    size_t i;
    uint8_t *mapping;
    DWORD old_protection;

    if (out_image == NULL) return XB_MACHO_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
    memset(&state, 0, sizeof(state));
    if (file_bytes == NULL || file_size == 0u)
        return XB_MACHO_INVALID_ARGUMENT;
    if (file_size > 64u * 1024u * 1024u)
        return XB_MACHO_UNSUPPORTED_IMAGE;
    if (!xb_parse_image(file_bytes, file_size, &state))
        return XB_MACHO_UNSUPPORTED_IMAGE;

    span = (size_t)(state.maximum_vm - state.minimum_vm);
    out_image->allocation_attempted = 1;
    mapping = (uint8_t *)VirtualAlloc(NULL, span, MEM_RESERVE | MEM_COMMIT,
                                      PAGE_READWRITE);
    if (mapping == NULL) return XB_MACHO_ALLOCATION_FAILED;

    out_image->allocation = mapping;
    out_image->allocation_size = span;
    out_image->preferred_base = state.minimum_vm;
    out_image->minimum_vm_address = state.minimum_vm;
    out_image->segment_count = state.segment_count;
    out_image->fixup_count = state.fixup_count;
    out_image->dependency_count = state.dependency_count;
    out_image->bind_count = state.bind_count;
    if (state.has_chained_fixups) {
        out_image->chained_fixups_offset =
            state.chained_fixups.data_offset;
        out_image->chained_fixups_size =
            state.chained_fixups.data_size;
        out_image->chained_pointer_count =
            state.chained_summary.pointer_count;
        out_image->chained_bind_count =
            state.chained_summary.bind_count;
        out_image->chained_rebase_count =
            state.chained_summary.rebase_count;
        out_image->chained_text_vm_address = state.text_vm_address;
    }
    memcpy(out_image->bind_intents, state.bind_intents,
           state.bind_count * sizeof(state.bind_intents[0]));
    for (i = 0u; i < state.segment_count; ++i) {
        out_image->segments[i].vm_address = state.segments[i].vm_address;
        out_image->segments[i].vm_size = state.segments[i].vm_size;
        out_image->segments[i].file_offset = state.segments[i].file_offset;
        out_image->segments[i].file_size = state.segments[i].file_size;
        out_image->segments[i].initial_protection =
            state.segments[i].initial_protection;
    }

    for (i = 0; i < state.segment_count; ++i) {
        const xb_segment_command_64 *segment = &state.segments[i];
        size_t destination = (size_t)(segment->vm_address - state.minimum_vm);
        if (segment->file_size != 0u) {
            memcpy(mapping + destination, file_bytes + (size_t)segment->file_offset,
                   (size_t)segment->file_size);
        }
    }

    for (i = 0; i < state.fixup_count; ++i) {
        const xb_fixup *fixup = &state.fixups[i];
        uintptr_t relocated = (uintptr_t)mapping +
            (uintptr_t)(fixup->target_vm_address - state.minimum_vm);
        size_t destination = (size_t)(fixup->vm_address - state.minimum_vm);
        memcpy(mapping + destination, &relocated, sizeof(relocated));
    }

    if (!xb_apply_chained_root_rebases(
            file_bytes, file_size, &state, mapping)) {
        if (!xb_macho_release_image(out_image))
            return XB_MACHO_PROTECTION_FAILED;
        return XB_MACHO_UNSUPPORTED_IMAGE;
    }

    if (!VirtualProtect(mapping, span, PAGE_NOACCESS, &old_protection)) {
        xb_macho_unload_image(out_image);
        return XB_MACHO_PROTECTION_FAILED;
    }

    for (i = 0; i < state.segment_count; ++i) {
        const xb_segment_command_64 *segment = &state.segments[i];
        size_t destination = (size_t)(segment->vm_address - state.minimum_vm);
        if (!VirtualProtect(mapping + destination, (SIZE_T)segment->vm_size,
                            xb_page_protection(segment->initial_protection),
                            &old_protection)) {
            xb_macho_unload_image(out_image);
            return XB_MACHO_PROTECTION_FAILED;
        }
    }
    if (!FlushInstructionCache(GetCurrentProcess(), mapping, span)) {
        xb_macho_unload_image(out_image);
        return XB_MACHO_PROTECTION_FAILED;
    }

    out_image->entry_address = (uintptr_t)mapping +
        (uintptr_t)(state.entry_vm - state.minimum_vm);
    return XB_MACHO_OK;
}

int xb_macho_release_image(xb_macho_loaded_image *image) {
    if (image == NULL) return 0;
    if (image->allocation != NULL &&
        !VirtualFree(image->allocation, 0, MEM_RELEASE))
        return 0;
    memset(image, 0, sizeof(*image));
    return 1;
}

void xb_macho_unload_image(xb_macho_loaded_image *image) {
    (void)xb_macho_release_image(image);
}

void *xb_macho_vm_address_to_host(const xb_macho_loaded_image *image,
                                 uint64_t guest_vm_address) {
    uint64_t offset;
    if (image == NULL || image->allocation == NULL ||
        guest_vm_address < image->minimum_vm_address) return NULL;
    offset = guest_vm_address - image->minimum_vm_address;
    if (offset >= image->allocation_size) return NULL;
    return (uint8_t *)image->allocation + (size_t)offset;
}

const char *xb_macho_status_name(xb_macho_status status) {
    switch (status) {
    case XB_MACHO_OK: return "ok";
    case XB_MACHO_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_IO_OR_FORMAT_ERROR: return "io_or_format_error";
    case XB_MACHO_UNSUPPORTED_IMAGE: return "unsupported_image";
    case XB_MACHO_INVALID_REBASE: return "invalid_rebase";
    case XB_MACHO_ALLOCATION_FAILED: return "allocation_failed";
    case XB_MACHO_PROTECTION_FAILED: return "protection_failed";
    default: return "unknown";
    }
}
