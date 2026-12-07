#define WIN32_LEAN_AND_MEAN
#include "macho_dylib_image_mapper.h"

#include <limits.h>
#include <string.h>

#include "macho_export_trie.h"
#include "macho_rebase_stream.h"
#include "macho_chained_fixups.h"

#define XB_MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define XB_MH_DYLIB UINT32_C(6)
#define XB_CPU_TYPE_X86_64 INT32_C(0x01000007)
#define XB_LC_SYMTAB UINT32_C(0x02)
#define XB_LC_DYLD_INFO UINT32_C(0x22)
#define XB_LC_DYLD_INFO_ONLY UINT32_C(0x80000022)
#define XB_LC_DYLD_EXPORTS_TRIE UINT32_C(0x80000033)
#define XB_LC_DYLD_CHAINED_FIXUPS UINT32_C(0x80000034)
#define XB_LC_SEGMENT_64 UINT32_C(0x19)
#define XB_LC_ID_DYLIB UINT32_C(0x0D)
#define XB_LC_LOAD_DYLIB UINT32_C(0x0000000C)
#define XB_LC_LOAD_WEAK_DYLIB UINT32_C(0x80000018)
#define XB_LC_REEXPORT_DYLIB UINT32_C(0x8000001F)
#define XB_LC_LAZY_LOAD_DYLIB UINT32_C(0x00000020)
#define XB_LC_LOAD_UPWARD_DYLIB UINT32_C(0x80000023)
#define XB_LC_RPATH UINT32_C(0x8000001C)
#define XB_PAGE_SIZE UINT64_C(4096)
#define XB_MAX_LOAD_COMMANDS 4096u
#define XB_MACHO_FILE_SIZE_LIMIT (64u * 1024u * 1024u)
#define XB_MACHO_SYMBOL_TABLE_LIMIT 65536u
#define XB_MACHO_BIND_STREAM_LIMIT (1024u * 1024u)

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

typedef struct xb_dylib_command {
    uint32_t command;
    uint32_t command_size;
    uint32_t name_offset;
    uint32_t timestamp;
    uint32_t current_version;
    uint32_t compatibility_version;
} xb_dylib_command;
#pragma pack(pop)

typedef struct xb_dylib_parse_state {
    xb_macho_dylib_segment segments[XB_MACHO_DYLIB_MAX_SEGMENTS];
    size_t segment_count;
    char install_name[XB_MACHO_DYLIB_NAME_CAPACITY];
    uint64_t minimum_vm;
    uint64_t maximum_vm;
    int has_install_name;
    int has_text;
    uint64_t text_vm_address;
    int has_symtab;
    int has_dyld_info;
    int has_export_trie;
    int has_chained_fixups;
    size_t dependency_count;
    uint32_t rebase_stream_offset;
    uint32_t rebase_stream_size;
    uint32_t bind_stream_offset;
    uint32_t bind_stream_size;
    uint32_t export_trie_offset;
    uint32_t export_trie_size;
    uint32_t chained_fixups_offset;
    uint32_t chained_fixups_size;
    xb_chained_fixups_summary chained_summary;
    uint32_t symbol_table_offset;
    uint32_t symbol_table_size;
    uint32_t string_table_offset;
    uint32_t string_table_size;
} xb_dylib_parse_state;

static int xb_range(size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total &&
           length <= (uint64_t)total - offset;
}

static int xb_ranges_overlap(
    uint64_t left_offset, uint64_t left_size,
    uint64_t right_offset, uint64_t right_size) {
    if (left_size == 0u || right_size == 0u) return 0;
    return left_offset < right_offset + right_size &&
           right_offset < left_offset + left_size;
}

static int xb_valid_protection(int32_t initial, int32_t maximum) {
    if (initial < 0 || maximum < 0 ||
        (initial & ~7) != 0 || (maximum & ~7) != 0 ||
        (initial & ~maximum) != 0 || (initial & 6) == 6)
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

static int xb_parse_install_name(
    const uint8_t *bytes,
    size_t command_offset,
    const xb_dylib_command *command,
    size_t file_size,
    char output[XB_MACHO_DYLIB_NAME_CAPACITY]) {
    size_t cursor, length = 0u;
    if (command->command_size < sizeof(*command) ||
        command->name_offset < sizeof(*command) ||
        command->name_offset >= command->command_size ||
        !xb_range(file_size, command_offset, command->command_size))
        return 0;

    cursor = command->name_offset;
    while (cursor < command->command_size &&
           bytes[command_offset + cursor] != 0u) {
        ++length;
        ++cursor;
    }
    if (cursor == command->command_size || length == 0u ||
        length >= XB_MACHO_DYLIB_NAME_CAPACITY)
        return 0;

    memset(output, 0, XB_MACHO_DYLIB_NAME_CAPACITY);
    memcpy(output, bytes + command_offset + command->name_offset, length);
    return 1;
}

static int xb_parse_rpath(
    const uint8_t *bytes,
    size_t command_offset,
    const xb_load_command *command,
    size_t file_size) {
    uint32_t path_offset;
    size_t cursor, length = 0u;
    if (command->command_size < 12u ||
        !xb_range(file_size, command_offset, command->command_size))
        return 0;
    path_offset = (uint32_t)bytes[command_offset + 8u] |
        ((uint32_t)bytes[command_offset + 9u] << 8u) |
        ((uint32_t)bytes[command_offset + 10u] << 16u) |
        ((uint32_t)bytes[command_offset + 11u] << 24u);
    if (path_offset < 12u || path_offset >= command->command_size)
        return 0;
    cursor = path_offset;
    while (cursor < command->command_size &&
           bytes[command_offset + cursor] != 0u) {
        ++cursor;
        ++length;
    }
    return cursor < command->command_size && length > 0u &&
           length < XB_MACHO_DYLIB_NAME_CAPACITY;
}


static int xb_parse_symtab_command(
    const uint8_t *bytes,
    size_t command_offset,
    const xb_load_command *command,
    size_t file_size,
    xb_dylib_parse_state *state) {
    uint32_t symbol_offset, symbol_count, string_offset, string_size;
    uint64_t symbol_bytes;
    if (state == NULL || command->command_size != 24u ||
        !xb_range(file_size, command_offset, command->command_size))
        return 0;
    symbol_offset = (uint32_t)bytes[command_offset + 8u] |
        ((uint32_t)bytes[command_offset + 9u] << 8u) |
        ((uint32_t)bytes[command_offset + 10u] << 16u) |
        ((uint32_t)bytes[command_offset + 11u] << 24u);
    symbol_count = (uint32_t)bytes[command_offset + 12u] |
        ((uint32_t)bytes[command_offset + 13u] << 8u) |
        ((uint32_t)bytes[command_offset + 14u] << 16u) |
        ((uint32_t)bytes[command_offset + 15u] << 24u);
    string_offset = (uint32_t)bytes[command_offset + 16u] |
        ((uint32_t)bytes[command_offset + 17u] << 8u) |
        ((uint32_t)bytes[command_offset + 18u] << 16u) |
        ((uint32_t)bytes[command_offset + 19u] << 24u);
    string_size = (uint32_t)bytes[command_offset + 20u] |
        ((uint32_t)bytes[command_offset + 21u] << 8u) |
        ((uint32_t)bytes[command_offset + 22u] << 16u) |
        ((uint32_t)bytes[command_offset + 23u] << 24u);
    if (symbol_count > XB_MACHO_SYMBOL_TABLE_LIMIT) return 0;
    symbol_bytes = (uint64_t)symbol_count * UINT64_C(16);
    if (!xb_range(file_size, symbol_offset, symbol_bytes) ||
        !xb_range(file_size, string_offset, string_size) ||
        (symbol_count != 0u && string_size == 0u))
        return 0;
    state->symbol_table_offset = symbol_offset;
    state->symbol_table_size = (uint32_t)symbol_bytes;
    state->string_table_offset = string_offset;
    state->string_table_size = string_size;
    return 1;
}

static int xb_parse_dyld_info_command(
    const uint8_t *bytes,
    size_t command_offset,
    const xb_load_command *command,
    size_t file_size,
    xb_dylib_parse_state *state) {
    uint32_t rebase_offset, rebase_size, bind_offset, bind_size;
    uint32_t weak_bind_size, lazy_bind_size, export_offset, export_size;
    if (command->command_size != 48u ||
        !xb_range(file_size, command_offset, command->command_size))
        return 0;
    rebase_offset = (uint32_t)bytes[command_offset + 8u] |
        ((uint32_t)bytes[command_offset + 9u] << 8u) |
        ((uint32_t)bytes[command_offset + 10u] << 16u) |
        ((uint32_t)bytes[command_offset + 11u] << 24u);
    rebase_size = (uint32_t)bytes[command_offset + 12u] |
        ((uint32_t)bytes[command_offset + 13u] << 8u) |
        ((uint32_t)bytes[command_offset + 14u] << 16u) |
        ((uint32_t)bytes[command_offset + 15u] << 24u);
    bind_offset = (uint32_t)bytes[command_offset + 16u] |
        ((uint32_t)bytes[command_offset + 17u] << 8u) |
        ((uint32_t)bytes[command_offset + 18u] << 16u) |
        ((uint32_t)bytes[command_offset + 19u] << 24u);
    bind_size = (uint32_t)bytes[command_offset + 20u] |
        ((uint32_t)bytes[command_offset + 21u] << 8u) |
        ((uint32_t)bytes[command_offset + 22u] << 16u) |
        ((uint32_t)bytes[command_offset + 23u] << 24u);
    weak_bind_size = (uint32_t)bytes[command_offset + 28u] |
        ((uint32_t)bytes[command_offset + 29u] << 8u) |
        ((uint32_t)bytes[command_offset + 30u] << 16u) |
        ((uint32_t)bytes[command_offset + 31u] << 24u);
    lazy_bind_size = (uint32_t)bytes[command_offset + 36u] |
        ((uint32_t)bytes[command_offset + 37u] << 8u) |
        ((uint32_t)bytes[command_offset + 38u] << 16u) |
        ((uint32_t)bytes[command_offset + 39u] << 24u);
    export_offset = (uint32_t)bytes[command_offset + 40u] |
        ((uint32_t)bytes[command_offset + 41u] << 8u) |
        ((uint32_t)bytes[command_offset + 42u] << 16u) |
        ((uint32_t)bytes[command_offset + 43u] << 24u);
    export_size = (uint32_t)bytes[command_offset + 44u] |
        ((uint32_t)bytes[command_offset + 45u] << 8u) |
        ((uint32_t)bytes[command_offset + 46u] << 16u) |
        ((uint32_t)bytes[command_offset + 47u] << 24u);
    if (weak_bind_size != 0u || lazy_bind_size != 0u ||
        rebase_size > XB_REBASE_STREAM_LIMIT ||
        bind_size > XB_MACHO_BIND_STREAM_LIMIT ||
        !xb_range(file_size, rebase_offset, rebase_size) ||
        !xb_range(file_size, bind_offset, bind_size))
        return 0;
    if (rebase_size != 0u) {
        if (rebase_offset == 0u || state == NULL)
            return 0;
        state->rebase_stream_offset = rebase_offset;
        state->rebase_stream_size = rebase_size;
    }
    if (bind_size != 0u) {
        if (state == NULL) return 0;
        state->bind_stream_offset = bind_offset;
        state->bind_stream_size = bind_size;
    }
    if (xb_ranges_overlap(rebase_offset, rebase_size,
                          bind_offset, bind_size))
        return 0;
    if (export_size != 0u) {
        if (state == NULL || state->has_export_trie ||
            export_size > XB_EXPORT_TRIE_MAX_BYTES ||
            export_offset == 0u ||
            !xb_range(file_size, export_offset, export_size))
            return 0;
        state->has_export_trie = 1;
        state->export_trie_offset = export_offset;
        state->export_trie_size = export_size;
    }
    return 1;
}

static int xb_parse_exports_trie_command(
    const uint8_t *bytes,
    size_t command_offset,
    const xb_load_command *command,
    size_t file_size,
    xb_dylib_parse_state *state) {
    uint32_t data_offset, data_size;
    if (state == NULL || state->has_export_trie ||
        command->command_size != 16u ||
        !xb_range(file_size, command_offset, command->command_size))
        return 0;
    data_offset = (uint32_t)bytes[command_offset + 8u] |
        ((uint32_t)bytes[command_offset + 9u] << 8u) |
        ((uint32_t)bytes[command_offset + 10u] << 16u) |
        ((uint32_t)bytes[command_offset + 11u] << 24u);
    data_size = (uint32_t)bytes[command_offset + 12u] |
        ((uint32_t)bytes[command_offset + 13u] << 8u) |
        ((uint32_t)bytes[command_offset + 14u] << 16u) |
        ((uint32_t)bytes[command_offset + 15u] << 24u);
    if (data_size == 0u || data_size > XB_EXPORT_TRIE_MAX_BYTES ||
        data_offset == 0u ||
        !xb_range(file_size, data_offset, data_size))
        return 0;
    state->has_export_trie = 1;
    state->export_trie_offset = data_offset;
    state->export_trie_size = data_size;
    return 1;
}

static int xb_parse_chained_fixups_command(
    const uint8_t *bytes,
    size_t command_offset,
    const xb_load_command *command,
    size_t file_size,
    xb_dylib_parse_state *state) {
    uint32_t data_offset, data_size;
    if (state == NULL || state->has_chained_fixups ||
        command->command_size != 16u ||
        !xb_range(file_size, command_offset, command->command_size))
        return 0;
    data_offset = (uint32_t)bytes[command_offset + 8u] |
        ((uint32_t)bytes[command_offset + 9u] << 8u) |
        ((uint32_t)bytes[command_offset + 10u] << 16u) |
        ((uint32_t)bytes[command_offset + 11u] << 24u);
    data_size = (uint32_t)bytes[command_offset + 12u] |
        ((uint32_t)bytes[command_offset + 13u] << 8u) |
        ((uint32_t)bytes[command_offset + 14u] << 16u) |
        ((uint32_t)bytes[command_offset + 15u] << 24u);
    if (data_offset == 0u || data_size < 28u ||
        data_size > XB_CHAINED_FIXUPS_MAX_PAYLOAD ||
        !xb_range(file_size, data_offset, data_size))
        return 0;
    state->has_chained_fixups = 1;
    state->chained_fixups_offset = data_offset;
    state->chained_fixups_size = data_size;
    return 1;
}

static int xb_is_dependency_command(uint32_t command) {
    return command == XB_LC_LOAD_DYLIB ||
           command == XB_LC_LOAD_WEAK_DYLIB ||
           command == XB_LC_REEXPORT_DYLIB ||
           command == XB_LC_LAZY_LOAD_DYLIB ||
           command == XB_LC_LOAD_UPWARD_DYLIB;
}

static int xb_rebase_target_is_mapped(
    const xb_dylib_parse_state *state, uint64_t target) {
    size_t i;
    for (i = 0u; i < state->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &state->segments[i];
        if (target >= segment->vm_address &&
            target - segment->vm_address < segment->vm_size)
            return 1;
    }
    return 0;
}

static int xb_validate_rebase_stream(
    const uint8_t *bytes, size_t file_size,
    const xb_dylib_parse_state *state) {
    xb_rebase_segment_layout layouts[XB_REBASE_MAX_SEGMENTS];
    xb_rebase_intent intents[XB_REBASE_MAX_INTENTS];
    size_t i, intent_count = 0u;
    size_t linkedit_count = 0u;
    xb_rebase_status status;

    if (state->rebase_stream_size == 0u) return 1;
    for (i = 0u; i < state->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &state->segments[i];
        layouts[i].vm_size = segment->vm_size;
        layouts[i].file_size = segment->file_size;
        if (memcmp(segment->name, "__LINKEDIT", 10u) == 0) {
            uint64_t relative;
            if (++linkedit_count != 1u ||
                state->rebase_stream_offset < segment->file_offset)
                return 0;
            relative = (uint64_t)state->rebase_stream_offset -
                       segment->file_offset;
            if (relative > segment->file_size ||
                state->rebase_stream_size > segment->file_size - relative)
                return 0;
        }
    }
    if (linkedit_count != 1u) return 0;
    status = xb_macho_parse_classic_rebase_stream(
        bytes + state->rebase_stream_offset, state->rebase_stream_size,
        layouts, state->segment_count, intents, XB_REBASE_MAX_INTENTS,
        &intent_count);
    if (status != XB_REBASE_OK) return 0;
    for (i = 0u; i < intent_count; ++i) {
        const xb_rebase_intent *intent = &intents[i];
        const xb_macho_dylib_segment *segment =
            &state->segments[intent->segment_index];
        uint64_t file_offset = segment->file_offset +
                               intent->segment_offset;
        uint64_t target = 0u;
        if (file_offset > (uint64_t)file_size ||
            sizeof(target) > (uint64_t)file_size - file_offset)
            return 0;
        memcpy(&target, bytes + (size_t)file_offset, sizeof(target));
        if (!xb_rebase_target_is_mapped(state, target)) return 0;
    }
    return 1;
}
static int xb_validate_chained_fixups_stream(
    const uint8_t *bytes, size_t file_size,
    xb_dylib_parse_state *state) {
    xb_chained_segment_layout layouts[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb_chained_fixups_summary summary;
    size_t i, linkedit_count = 0u;
    xb_chained_fixups_status status;

    memset(&state->chained_summary, 0, sizeof(state->chained_summary));
    if (state->chained_fixups_size == 0u) return 1;
    for (i = 0u; i < state->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &state->segments[i];
        layouts[i].vm_address = segment->vm_address;
        layouts[i].vm_size = segment->vm_size;
        layouts[i].file_offset = segment->file_offset;
        layouts[i].file_size = segment->file_size;
        if (memcmp(segment->name, "__LINKEDIT", 10u) == 0) {
            uint64_t relative;
            if (++linkedit_count != 1u ||
                state->chained_fixups_offset < segment->file_offset)
                return 0;
            relative = (uint64_t)state->chained_fixups_offset -
                       segment->file_offset;
            if (relative > segment->file_size ||
                state->chained_fixups_size > segment->file_size - relative)
                return 0;
        }
    }
    if (linkedit_count != 1u) return 0;
    status = xb_macho_validate_chained_fixups(
        bytes, file_size, state->chained_fixups_offset,
        state->chained_fixups_size, layouts, state->segment_count,
        state->text_vm_address, state->dependency_count, &summary);
    if (status != XB_CHAINED_FIXUPS_OK) return 0;
    state->chained_summary = summary;
    return 1;
}

static int xb_parse_dylib(const uint8_t *bytes, size_t size,
                          xb_dylib_parse_state *state) {
    xb_mach_header_64 header;
    size_t cursor, command_end;
    uint32_t i;

    if (size < sizeof(header)) return 0;
    memcpy(&header, bytes, sizeof(header));
    if (header.magic != XB_MH_MAGIC_64 ||
        header.cpu_type != XB_CPU_TYPE_X86_64 ||
        header.file_type != XB_MH_DYLIB ||
        header.command_count == 0u ||
        header.command_count > XB_MAX_LOAD_COMMANDS ||
        header.reserved != 0u ||
        !xb_range(size, sizeof(header), header.command_bytes))
        return 0;

    cursor = sizeof(header);
    command_end = cursor + (size_t)header.command_bytes;
    for (i = 0u; i < header.command_count; ++i) {
        xb_load_command command;
        if (cursor > command_end ||
            command_end - cursor < sizeof(command))
            return 0;
        memcpy(&command, bytes + cursor, sizeof(command));
        if (command.command_size < sizeof(command) ||
            (command.command_size & 3u) != 0u ||
            command.command_size > command_end - cursor)
            return 0;

        if (command.command == XB_LC_SEGMENT_64) {
            xb_segment_command_64 segment;
            xb_macho_dylib_segment *record;
            size_t j;
            uint64_t segment_end;
            if (command.command_size != sizeof(segment) ||
                state->segment_count >= XB_MACHO_DYLIB_MAX_SEGMENTS)
                return 0;
            memcpy(&segment, bytes + cursor, sizeof(segment));
            if (segment.section_count != 0u ||
                segment.vm_size == 0u ||
                segment.vm_address % XB_PAGE_SIZE != 0u ||
                segment.vm_size % XB_PAGE_SIZE != 0u ||
                segment.file_offset % XB_PAGE_SIZE != 0u ||
                segment.file_size > segment.vm_size ||
                segment.flags != 0u ||
                !xb_range(size, segment.file_offset, segment.file_size) ||
                segment.vm_address > UINT64_MAX - segment.vm_size ||
                !xb_valid_protection(segment.initial_protection,
                                     segment.max_protection))
                return 0;
            segment_end = segment.vm_address + segment.vm_size;

            for (j = 0u; j < state->segment_count; ++j) {
                const xb_macho_dylib_segment *prior = &state->segments[j];
                uint64_t prior_end = prior->vm_address + prior->vm_size;
                if (segment.vm_address < prior_end &&
                    prior->vm_address < segment_end)
                    return 0;
                if (segment.file_size != 0u && prior->file_size != 0u) {
                    uint64_t segment_file_end =
                        segment.file_offset + segment.file_size;
                    uint64_t prior_file_end =
                        prior->file_offset + prior->file_size;
                    if (segment.file_offset < prior_file_end &&
                        prior->file_offset < segment_file_end)
                        return 0;
                }
            }

            if (memcmp(segment.name, "__TEXT", 6u) == 0) {
                if (state->has_text ||
                    (segment.initial_protection & 5) != 5 ||
                    (segment.initial_protection & 2) != 0)
                    return 0;
                state->has_text = 1;
                state->text_vm_address = segment.vm_address;
            }

            record = &state->segments[state->segment_count++];
            memset(record, 0, sizeof(*record));
            memcpy(record->name, segment.name, sizeof(record->name));
            record->vm_address = segment.vm_address;
            record->vm_size = segment.vm_size;
            record->file_offset = segment.file_offset;
            record->file_size = segment.file_size;
            record->initial_protection = segment.initial_protection;
        } else if (command.command == XB_LC_ID_DYLIB) {
            xb_dylib_command dylib;
            if (state->has_install_name ||
                command.command_size < sizeof(dylib))
                return 0;
            memcpy(&dylib, bytes + cursor, sizeof(dylib));
            if (!xb_parse_install_name(bytes, cursor, &dylib, size,
                                       state->install_name))
                return 0;
            state->has_install_name = 1;
        } else if (xb_is_dependency_command(command.command)) {
            xb_dylib_command dependency;
            char dependency_name[XB_MACHO_DYLIB_NAME_CAPACITY];
            if (command.command_size < sizeof(dependency)) return 0;
            memcpy(&dependency, bytes + cursor, sizeof(dependency));
            if (!xb_parse_install_name(bytes, cursor, &dependency, size,
                                       dependency_name)) return 0;
            ++state->dependency_count;
        } else if (command.command == XB_LC_RPATH) {
            if (!xb_parse_rpath(bytes, cursor, &command, size)) return 0;
        } else if (command.command == XB_LC_SYMTAB) {
            if (state->has_symtab ||
                !xb_parse_symtab_command(
                    bytes, cursor, &command, size, state))
                return 0;
            state->has_symtab = 1;
        } else if (command.command == XB_LC_DYLD_INFO ||
                   command.command == XB_LC_DYLD_INFO_ONLY) {
            if (state->has_dyld_info ||
                !xb_parse_dyld_info_command(
                    bytes, cursor, &command, size, state))
                return 0;
            state->has_dyld_info = 1;
        } else if (command.command == XB_LC_DYLD_EXPORTS_TRIE) {
            if (!xb_parse_exports_trie_command(
                    bytes, cursor, &command, size, state))
                return 0;
        } else if (command.command == XB_LC_DYLD_CHAINED_FIXUPS) {
            if (!xb_parse_chained_fixups_command(
                    bytes, cursor, &command, size, state))
                return 0;
        } else {
            /* Unsupported metadata and unknown load commands fail closed. */
            return 0;
        }
        cursor += command.command_size;
    }

    if (cursor != command_end || state->segment_count == 0u ||
        !state->has_install_name || !state->has_text)
        return 0;
    if (state->rebase_stream_size != 0u &&
        state->rebase_stream_offset < command_end)
        return 0;
    if (state->has_export_trie &&
        state->export_trie_offset < command_end)
        return 0;
    if (state->has_chained_fixups &&
        (state->chained_fixups_offset < command_end ||
         state->rebase_stream_size != 0u ||
         state->bind_stream_size != 0u))
        return 0;
    if (xb_ranges_overlap(
            state->rebase_stream_offset, state->rebase_stream_size,
            state->export_trie_offset, state->export_trie_size) ||
        xb_ranges_overlap(
            state->bind_stream_offset, state->bind_stream_size,
            state->export_trie_offset, state->export_trie_size) ||
        xb_ranges_overlap(
            state->chained_fixups_offset, state->chained_fixups_size,
            state->rebase_stream_offset, state->rebase_stream_size) ||
        xb_ranges_overlap(
            state->chained_fixups_offset, state->chained_fixups_size,
            state->bind_stream_offset, state->bind_stream_size) ||
        xb_ranges_overlap(
            state->chained_fixups_offset, state->chained_fixups_size,
            state->export_trie_offset, state->export_trie_size) ||
        xb_ranges_overlap(
            state->chained_fixups_offset, state->chained_fixups_size,
            state->symbol_table_offset, state->symbol_table_size) ||
        xb_ranges_overlap(
            state->chained_fixups_offset, state->chained_fixups_size,
            state->string_table_offset, state->string_table_size))
        return 0;

    state->minimum_vm = UINT64_MAX;
    state->maximum_vm = 0u;
    for (i = 0u; i < state->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &state->segments[i];
        uint64_t segment_end = segment->vm_address + segment->vm_size;
        if (segment->vm_address < state->minimum_vm)
            state->minimum_vm = segment->vm_address;
        if (segment_end > state->maximum_vm)
            state->maximum_vm = segment_end;
    }

    if (state->maximum_vm <= state->minimum_vm ||
        state->maximum_vm - state->minimum_vm > (uint64_t)SIZE_MAX ||
        state->maximum_vm - state->minimum_vm >
            (uint64_t)XB_MACHO_DYLIB_MAX_VM_SPAN)
        return 0;
    if (!xb_validate_rebase_stream(bytes, size, state) ||
        !xb_validate_chained_fixups_stream(bytes, size, state))
        return 0;
    return 1;
}

xb_macho_dylib_map_status xb_macho_validate_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_dylib_image_plan *out_plan) {
    xb_dylib_parse_state state;

    if (out_plan == NULL) return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;
    memset(out_plan, 0, sizeof(*out_plan));
    memset(&state, 0, sizeof(state));
    if (file_bytes == NULL || file_size == 0u)
        return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;
    if (file_size > XB_MACHO_FILE_SIZE_LIMIT)
        return XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE;
    if (file_size < sizeof(xb_mach_header_64))
        return XB_MACHO_DYLIB_MAP_MALFORMED;
    {
        xb_mach_header_64 header;
        memcpy(&header, file_bytes, sizeof(header));
        if (header.magic != XB_MH_MAGIC_64 ||
            header.cpu_type != XB_CPU_TYPE_X86_64 ||
            header.file_type != XB_MH_DYLIB)
            return XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE;
    }
    if (!xb_parse_dylib(file_bytes, file_size, &state))
        return XB_MACHO_DYLIB_MAP_MALFORMED;

    out_plan->format_version = XB_MACHO_DYLIB_PLAN_VERSION;
    out_plan->segment_count = state.segment_count;
    out_plan->minimum_vm_address = state.minimum_vm;
    out_plan->maximum_vm_address = state.maximum_vm;
    out_plan->allocation_size =
        (size_t)(state.maximum_vm - state.minimum_vm);
    out_plan->rebase_stream_offset = state.rebase_stream_offset;
    out_plan->rebase_stream_size = state.rebase_stream_size;
    out_plan->chained_fixups_offset = state.chained_fixups_offset;
    out_plan->chained_fixups_size = state.chained_fixups_size;
    out_plan->chained_pointer_count = state.chained_summary.pointer_count;
    out_plan->chained_bind_count = state.chained_summary.bind_count;
    out_plan->chained_rebase_count = state.chained_summary.rebase_count;
    out_plan->dependency_count = (uint32_t)state.dependency_count;
    out_plan->chained_text_vm_address = state.chained_fixups_size != 0u
        ? state.text_vm_address : 0u;
    memcpy(out_plan->install_name, state.install_name,
           sizeof(out_plan->install_name));
    memcpy(out_plan->segments, state.segments,
           state.segment_count * sizeof(state.segments[0]));
    return XB_MACHO_DYLIB_MAP_OK;
}

static int xb_dylib_plans_equal(
    const xb_macho_dylib_image_plan *left,
    const xb_macho_dylib_image_plan *right) {
    if (left->format_version != right->format_version ||
        left->segment_count != right->segment_count ||
        left->minimum_vm_address != right->minimum_vm_address ||
        left->maximum_vm_address != right->maximum_vm_address ||
        left->allocation_size != right->allocation_size ||
        left->rebase_stream_offset != right->rebase_stream_offset ||
        left->rebase_stream_size != right->rebase_stream_size ||
        left->chained_fixups_offset != right->chained_fixups_offset ||
        left->chained_fixups_size != right->chained_fixups_size ||
        left->chained_pointer_count != right->chained_pointer_count ||
        left->chained_bind_count != right->chained_bind_count ||
        left->chained_rebase_count != right->chained_rebase_count ||
        left->dependency_count != right->dependency_count ||
        left->chained_text_vm_address != right->chained_text_vm_address ||
        memcmp(left->install_name, right->install_name,
               sizeof(left->install_name)) != 0 ||
        left->segment_count > XB_MACHO_DYLIB_MAX_SEGMENTS)
        return 0;
    return memcmp(left->segments, right->segments,
                  left->segment_count * sizeof(left->segments[0])) == 0;
}

static xb_macho_dylib_map_status xb_macho_map_from_plan(
    const uint8_t *file_bytes,
    const xb_macho_dylib_image_plan *plan,
    xb_macho_mapped_dylib *out_image) {
    size_t i;
    uint8_t *mapping;
    DWORD old_protection;

    memset(out_image, 0, sizeof(*out_image));
    out_image->allocation_attempted = 1;
    mapping = (uint8_t *)VirtualAlloc(NULL, plan->allocation_size,
                                      MEM_RESERVE | MEM_COMMIT,
                                      PAGE_READWRITE);
    if (mapping == NULL) return XB_MACHO_DYLIB_MAP_ALLOCATION_FAILED;

    out_image->allocation = mapping;
    out_image->allocation_size = plan->allocation_size;
    out_image->preferred_base = plan->minimum_vm_address;
    out_image->minimum_vm_address = plan->minimum_vm_address;
    out_image->segment_count = plan->segment_count;
    memcpy(out_image->install_name, plan->install_name,
           sizeof(out_image->install_name));
    memcpy(out_image->segments, plan->segments,
           plan->segment_count * sizeof(plan->segments[0]));

    /* VirtualAlloc zeroes the entire reservation, including segment tails and gaps. */
    for (i = 0u; i < plan->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &plan->segments[i];
        size_t destination =
            (size_t)(segment->vm_address - plan->minimum_vm_address);
        if (segment->file_size != 0u) {
            memcpy(mapping + destination,
                   file_bytes + (size_t)segment->file_offset,
                   (size_t)segment->file_size);
        }
    }

    if (!VirtualProtect(mapping, plan->allocation_size,
                        PAGE_NOACCESS, &old_protection)) {
        return xb_macho_unmap_dylib_image(out_image)
            ? XB_MACHO_DYLIB_MAP_PROTECTION_FAILED
            : XB_MACHO_DYLIB_MAP_CLEANUP_FAILED;
    }
    for (i = 0u; i < plan->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &plan->segments[i];
        size_t destination =
            (size_t)(segment->vm_address - plan->minimum_vm_address);
        if (!VirtualProtect(mapping + destination, (SIZE_T)segment->vm_size,
                            xb_page_protection(segment->initial_protection),
                            &old_protection)) {
            return xb_macho_unmap_dylib_image(out_image)
                ? XB_MACHO_DYLIB_MAP_PROTECTION_FAILED
                : XB_MACHO_DYLIB_MAP_CLEANUP_FAILED;
        }
    }
    if (!FlushInstructionCache(GetCurrentProcess(), mapping,
                               plan->allocation_size)) {
        return xb_macho_unmap_dylib_image(out_image)
            ? XB_MACHO_DYLIB_MAP_PROTECTION_FAILED
            : XB_MACHO_DYLIB_MAP_CLEANUP_FAILED;
    }
    return XB_MACHO_DYLIB_MAP_OK;
}

xb_macho_dylib_map_status xb_macho_map_validated_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    const xb_macho_dylib_image_plan *validated_plan,
    xb_macho_mapped_dylib *out_image) {
    xb_macho_dylib_image_plan current_plan;
    xb_macho_dylib_map_status status;

    if (out_image == NULL) return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
    if (validated_plan == NULL)
        return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;

    status = xb_macho_validate_dylib_image(
        file_bytes, file_size, &current_plan);
    if (status != XB_MACHO_DYLIB_MAP_OK) return status;
    if (!xb_dylib_plans_equal(validated_plan, &current_plan))
        return XB_MACHO_DYLIB_MAP_MALFORMED;
    return xb_macho_map_from_plan(file_bytes, &current_plan, out_image);
}

xb_macho_dylib_map_status xb_macho_map_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_mapped_dylib *out_image) {
    xb_macho_dylib_image_plan plan;
    xb_macho_dylib_map_status status;

    if (out_image == NULL) return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
    status = xb_macho_validate_dylib_image(file_bytes, file_size, &plan);
    if (status != XB_MACHO_DYLIB_MAP_OK) return status;
    return xb_macho_map_from_plan(file_bytes, &plan, out_image);
}

int xb_macho_unmap_dylib_image(xb_macho_mapped_dylib *image) {
    if (image == NULL) return 0;
    if (image->allocation != NULL &&
        !VirtualFree(image->allocation, 0, MEM_RELEASE))
        return 0;
    memset(image, 0, sizeof(*image));
    return 1;
}

void *xb_macho_dylib_vm_address_to_host(
    const xb_macho_mapped_dylib *image,
    uint64_t guest_vm_address) {
    size_t i;
    if (image == NULL || image->allocation == NULL ||
        guest_vm_address < image->minimum_vm_address)
        return NULL;
    for (i = 0u; i < image->segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &image->segments[i];
        if (guest_vm_address >= segment->vm_address &&
            guest_vm_address - segment->vm_address < segment->vm_size) {
            uint64_t allocation_offset =
                guest_vm_address - image->minimum_vm_address;
            if (allocation_offset >= (uint64_t)image->allocation_size)
                return NULL;
            return (uint8_t *)image->allocation +
                   (size_t)allocation_offset;
        }
    }
    return NULL;
}

const char *xb_macho_dylib_map_status_name(
    xb_macho_dylib_map_status status) {
    switch (status) {
    case XB_MACHO_DYLIB_MAP_OK: return "ok";
    case XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_DYLIB_MAP_UNSUPPORTED_IMAGE: return "unsupported_image";
    case XB_MACHO_DYLIB_MAP_MALFORMED: return "malformed";
    case XB_MACHO_DYLIB_MAP_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB_MACHO_DYLIB_MAP_ALLOCATION_FAILED: return "allocation_failed";
    case XB_MACHO_DYLIB_MAP_PROTECTION_FAILED: return "protection_failed";
    case XB_MACHO_DYLIB_MAP_CLEANUP_FAILED: return "cleanup_failed";
    default: return "unknown";
    }
}
