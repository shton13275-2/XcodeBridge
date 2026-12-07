#define WIN32_LEAN_AND_MEAN
#include "macho_dylib_image_mapper.h"

#include <limits.h>
#include <string.h>

#define XB_MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define XB_MH_DYLIB UINT32_C(6)
#define XB_CPU_TYPE_X86_64 INT32_C(0x01000007)
#define XB_LC_SEGMENT_64 UINT32_C(0x19)
#define XB_LC_ID_DYLIB UINT32_C(0x0D)
#define XB_PAGE_SIZE UINT64_C(4096)
#define XB_MAX_LOAD_COMMANDS 4096u
#define XB_MACHO_FILE_SIZE_LIMIT (64u * 1024u * 1024u)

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
} xb_dylib_parse_state;

static int xb_range(size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total &&
           length <= (uint64_t)total - offset;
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
        } else {
            /* Dependencies and all dyld fixup/initializer commands are unsupported. */
            return 0;
        }
        cursor += command.command_size;
    }

    if (cursor != command_end || state->segment_count == 0u ||
        !state->has_install_name || !state->has_text)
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
    return 1;
}

xb_macho_dylib_map_status xb_macho_map_dylib_image(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_macho_mapped_dylib *out_image) {
    xb_dylib_parse_state state;
    size_t span, i;
    uint8_t *mapping;
    DWORD old_protection;

    if (out_image == NULL) return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;
    memset(out_image, 0, sizeof(*out_image));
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

    span = (size_t)(state.maximum_vm - state.minimum_vm);
    out_image->allocation_attempted = 1;
    mapping = (uint8_t *)VirtualAlloc(NULL, span, MEM_RESERVE | MEM_COMMIT,
                                      PAGE_READWRITE);
    if (mapping == NULL) return XB_MACHO_DYLIB_MAP_ALLOCATION_FAILED;

    out_image->allocation = mapping;
    out_image->allocation_size = span;
    out_image->preferred_base = state.minimum_vm;
    out_image->minimum_vm_address = state.minimum_vm;
    out_image->segment_count = state.segment_count;
    memcpy(out_image->install_name, state.install_name,
           sizeof(out_image->install_name));
    memcpy(out_image->segments, state.segments,
           state.segment_count * sizeof(state.segments[0]));

    /* VirtualAlloc zeroes the entire reservation, including segment tails and gaps. */
    for (i = 0u; i < state.segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &state.segments[i];
        size_t destination =
            (size_t)(segment->vm_address - state.minimum_vm);
        if (segment->file_size != 0u) {
            memcpy(mapping + destination,
                   file_bytes + (size_t)segment->file_offset,
                   (size_t)segment->file_size);
        }
    }

    if (!VirtualProtect(mapping, span, PAGE_NOACCESS, &old_protection)) {
        xb_macho_unmap_dylib_image(out_image);
        return XB_MACHO_DYLIB_MAP_PROTECTION_FAILED;
    }
    for (i = 0u; i < state.segment_count; ++i) {
        const xb_macho_dylib_segment *segment = &state.segments[i];
        size_t destination =
            (size_t)(segment->vm_address - state.minimum_vm);
        if (!VirtualProtect(mapping + destination, (SIZE_T)segment->vm_size,
                            xb_page_protection(segment->initial_protection),
                            &old_protection)) {
            xb_macho_unmap_dylib_image(out_image);
            return XB_MACHO_DYLIB_MAP_PROTECTION_FAILED;
        }
    }
    if (!FlushInstructionCache(GetCurrentProcess(), mapping, span)) {
        xb_macho_unmap_dylib_image(out_image);
        return XB_MACHO_DYLIB_MAP_PROTECTION_FAILED;
    }
    return XB_MACHO_DYLIB_MAP_OK;
}

void xb_macho_unmap_dylib_image(xb_macho_mapped_dylib *image) {
    if (image == NULL) return;
    if (image->allocation != NULL)
        VirtualFree(image->allocation, 0, MEM_RELEASE);
    memset(image, 0, sizeof(*image));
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
    default: return "unknown";
    }
}
