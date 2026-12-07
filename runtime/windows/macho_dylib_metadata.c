#include "macho_dylib_metadata.h"

#include <string.h>

#define XB_MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define XB_CPU_TYPE_X86_64 INT32_C(0x01000007)
#define XB_CPU_TYPE_ARM64 INT32_C(0x0100000C)
#define XB_HEADER_SIZE 32u
#define XB_LOAD_COMMAND_SIZE 8u
#define XB_DYLIB_COMMAND_SIZE 24u
#define XB_MAX_COMMANDS 4096u

static uint32_t xb_read_u32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int xb_range(size_t total, size_t offset, size_t length) {
    return offset <= total && length <= total - offset;
}

xb_dylib_metadata_status xb_macho_inspect_dylib_metadata(
    const uint8_t *file_bytes,
    size_t file_size,
    xb_dylib_dependency *dependencies,
    size_t dependency_capacity,
    size_t *dependency_count) {
    uint32_t magic, cpu_type, command_count, command_bytes;
    size_t cursor, command_end, found = 0;
    uint32_t i;

    if (dependency_count == NULL) return XB_DYLIB_METADATA_INVALID_ARGUMENT;
    *dependency_count = 0;
    if (file_bytes == NULL || file_size < XB_HEADER_SIZE ||
        (dependency_capacity != 0u && dependencies == NULL))
        return XB_DYLIB_METADATA_INVALID_ARGUMENT;

    magic = xb_read_u32(file_bytes);
    cpu_type = xb_read_u32(file_bytes + 4u);
    command_count = xb_read_u32(file_bytes + 16u);
    command_bytes = xb_read_u32(file_bytes + 20u);
    if (magic != XB_MH_MAGIC_64 ||
        ((int32_t)cpu_type != XB_CPU_TYPE_X86_64 &&
         (int32_t)cpu_type != XB_CPU_TYPE_ARM64) ||
        command_count > XB_MAX_COMMANDS ||
        !xb_range(file_size, XB_HEADER_SIZE, command_bytes))
        return XB_DYLIB_METADATA_MALFORMED;

    cursor = XB_HEADER_SIZE;
    command_end = cursor + (size_t)command_bytes;
    for (i = 0; i < command_count; ++i) {
        uint32_t command, command_size;
        if (!xb_range(command_end, cursor, XB_LOAD_COMMAND_SIZE))
            return XB_DYLIB_METADATA_MALFORMED;
        command = xb_read_u32(file_bytes + cursor);
        command_size = xb_read_u32(file_bytes + cursor + 4u);
        if (command_size < XB_LOAD_COMMAND_SIZE ||
            (command_size & 3u) != 0u ||
            !xb_range(command_end, cursor, command_size))
            return XB_DYLIB_METADATA_MALFORMED;

        if (command == XB_MACHO_LC_LOAD_DYLIB ||
            command == XB_MACHO_LC_ID_DYLIB ||
            command == XB_MACHO_LC_LOAD_WEAK_DYLIB ||
            command == XB_MACHO_LC_REEXPORT_DYLIB ||
            command == XB_MACHO_LC_LAZY_LOAD_DYLIB ||
            command == XB_MACHO_LC_LOAD_UPWARD_DYLIB) {
            uint32_t name_offset, timestamp, current_version, compatibility;
            size_t name_length, j;
            xb_dylib_dependency item;
            if (command_size < XB_DYLIB_COMMAND_SIZE)
                return XB_DYLIB_METADATA_MALFORMED;
            name_offset = xb_read_u32(file_bytes + cursor + 8u);
            timestamp = xb_read_u32(file_bytes + cursor + 12u);
            current_version = xb_read_u32(file_bytes + cursor + 16u);
            compatibility = xb_read_u32(file_bytes + cursor + 20u);
            if (name_offset < XB_DYLIB_COMMAND_SIZE ||
                name_offset >= command_size)
                return XB_DYLIB_METADATA_MALFORMED;

            name_length = 0;
            for (j = name_offset; j < command_size; ++j) {
                if (file_bytes[cursor + j] == 0u) break;
                ++name_length;
            }
            if (j == command_size || name_length == 0u ||
                name_length >= XB_DYLIB_METADATA_NAME_CAPACITY)
                return XB_DYLIB_METADATA_MALFORMED;
            if (found >= dependency_capacity ||
                found >= XB_DYLIB_METADATA_MAX_DEPENDENCIES)
                return XB_DYLIB_METADATA_CAPACITY_EXCEEDED;

            memset(&item, 0, sizeof(item));
            memcpy(item.install_name, file_bytes + cursor + name_offset,
                   name_length);
            item.timestamp = timestamp;
            item.current_version = current_version;
            item.compatibility_version = compatibility;
            item.command = command;
            dependencies[found++] = item;
        }
        cursor += command_size;
    }

    if (cursor != command_end) return XB_DYLIB_METADATA_MALFORMED;
    *dependency_count = found;
    return XB_DYLIB_METADATA_OK;
}


xb_dylib_metadata_status xb_macho_inspect_rpaths(
    const uint8_t *file_bytes,
    size_t file_size,
    char (*runpaths)[XB_DYLIB_METADATA_NAME_CAPACITY],
    size_t runpath_capacity,
    size_t *runpath_count) {
    char staged[XB_DYLIB_METADATA_MAX_RPATHS][XB_DYLIB_METADATA_NAME_CAPACITY];
    uint32_t command_count, command_bytes, i;
    size_t cursor, command_end, found = 0u;

    if (runpath_count == NULL) return XB_DYLIB_METADATA_INVALID_ARGUMENT;
    *runpath_count = 0u;
    if (file_bytes == NULL || file_size < XB_HEADER_SIZE ||
        (runpath_capacity != 0u && runpaths == NULL))
        return XB_DYLIB_METADATA_INVALID_ARGUMENT;
    if (xb_read_u32(file_bytes) != XB_MH_MAGIC_64 ||
        ((int32_t)xb_read_u32(file_bytes + 4u) != XB_CPU_TYPE_X86_64 &&
         (int32_t)xb_read_u32(file_bytes + 4u) != XB_CPU_TYPE_ARM64))
        return XB_DYLIB_METADATA_MALFORMED;

    command_count = xb_read_u32(file_bytes + 16u);
    command_bytes = xb_read_u32(file_bytes + 20u);
    if (command_count > XB_MAX_COMMANDS ||
        !xb_range(file_size, XB_HEADER_SIZE, command_bytes))
        return XB_DYLIB_METADATA_MALFORMED;

    cursor = XB_HEADER_SIZE;
    command_end = cursor + (size_t)command_bytes;
    for (i = 0u; i < command_count; ++i) {
        uint32_t command, command_size;
        if (!xb_range(command_end, cursor, XB_LOAD_COMMAND_SIZE))
            return XB_DYLIB_METADATA_MALFORMED;
        command = xb_read_u32(file_bytes + cursor);
        command_size = xb_read_u32(file_bytes + cursor + 4u);
        if (command_size < XB_LOAD_COMMAND_SIZE ||
            (command_size & 3u) != 0u ||
            !xb_range(command_end, cursor, command_size))
            return XB_DYLIB_METADATA_MALFORMED;

        if (command == UINT32_C(0x8000001C)) {
            uint32_t path_offset;
            size_t j, length;
            if (command_size < 12u) return XB_DYLIB_METADATA_MALFORMED;
            path_offset = xb_read_u32(file_bytes + cursor + 8u);
            if (path_offset < 12u || path_offset >= command_size)
                return XB_DYLIB_METADATA_MALFORMED;
            length = 0u;
            for (j = path_offset; j < command_size; ++j) {
                if (file_bytes[cursor + j] == 0u) break;
                ++length;
            }
            if (j == command_size || length == 0u ||
                length >= XB_DYLIB_METADATA_NAME_CAPACITY)
                return XB_DYLIB_METADATA_MALFORMED;
            if (found >= XB_DYLIB_METADATA_MAX_RPATHS ||
                found >= runpath_capacity)
                return XB_DYLIB_METADATA_CAPACITY_EXCEEDED;
            memset(staged[found], 0, sizeof(staged[found]));
            memcpy(staged[found], file_bytes + cursor + path_offset, length);
            ++found;
        }
        cursor += command_size;
    }
    if (cursor != command_end) return XB_DYLIB_METADATA_MALFORMED;
    for (i = 0u; i < found; ++i)
        memcpy(runpaths[i], staged[i], sizeof(staged[i]));
    *runpath_count = found;
    return XB_DYLIB_METADATA_OK;
}

const char *xb_dylib_metadata_status_name(xb_dylib_metadata_status status) {
    switch (status) {
    case XB_DYLIB_METADATA_OK: return "ok";
    case XB_DYLIB_METADATA_INVALID_ARGUMENT: return "invalid_argument";
    case XB_DYLIB_METADATA_MALFORMED: return "malformed";
    case XB_DYLIB_METADATA_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
