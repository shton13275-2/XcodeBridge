#include "objc_metadata_reader.h"
#include <stdlib.h>
#include <string.h>
#define MH_MAGIC_64 UINT32_C(0xFEEDFACF)
#define CPU_X86_64 UINT32_C(0x01000007)
#define MH_EXECUTE UINT32_C(2)
#define MH_DYLIB UINT32_C(6)
#define MH_BUNDLE UINT32_C(8)
#define LC_SEGMENT_64 UINT32_C(0x19)
#define S_ZEROFILL UINT32_C(0x1)
#define S_GB_ZEROFILL UINT32_C(0xC)
#define S_THREAD_LOCAL_ZEROFILL UINT32_C(0x12)
#define MAX_LOAD_COMMANDS 4096u
#define MAX_SEGMENTS 128u
#define MAX_SECTIONS 512u
#define MACH_HEADER_SIZE 32u
#define LOAD_COMMAND_SIZE 8u
#define SEGMENT_COMMAND_SIZE 72u
#define SECTION_SIZE 80u
#define CLASS_SIZE 40u
#define CLASS_RO_SIZE 72u
#define METHOD_HEADER_SIZE 8u
#define METHOD_RELATIVE UINT32_C(0x80000000)
#define METHOD_DIRECT_SELECTORS UINT32_C(0x40000000)
#define METHOD_ARRAY UINT32_C(0x00000001)
#define METHOD_ENTSIZE_MASK UINT32_C(0x0000FFFF)
#define FAST_DATA_MASK UINT64_C(0x00007FFFFFFFFFF8)
typedef struct objc_segment {
    uint64_t vm_address, vm_size, file_offset, file_size;
} objc_segment;
typedef struct objc_section {
    char section_name[17];
    char segment_name[17];
    uint64_t vm_address, size;
    uint32_t file_offset, flags;
} objc_section;
typedef struct objc_image {
    const uint8_t *bytes;
    size_t size, segment_count, section_count;
    objc_segment segments[MAX_SEGMENTS];
    objc_section sections[MAX_SECTIONS];
} objc_image;
static uint32_t read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) |
           ((uint32_t)p[2] << 16u) | ((uint32_t)p[3] << 24u);
}
static uint64_t read_u64(const uint8_t *p) {
    return (uint64_t)read_u32(p) | ((uint64_t)read_u32(p + 4u) << 32u);
}
static int range_valid(size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total &&
           length <= (uint64_t)total - offset;
}
static void copy_fixed_name(char destination[17], const uint8_t *source) {
    memcpy(destination, source, 16u);
    destination[16] = '\0';
}
static int parse_image(const uint8_t *bytes, size_t size, objc_image *image) {
    uint32_t ncmds, sizeofcmds, filetype;
    size_t offset, end, i;
    if (bytes == NULL || image == NULL || size < MACH_HEADER_SIZE)
        return 0;
    if (read_u32(bytes) != MH_MAGIC_64 || read_u32(bytes + 4u) != CPU_X86_64)
        return 0;
    filetype = read_u32(bytes + 12u);
    if (filetype != MH_EXECUTE && filetype != MH_DYLIB && filetype != MH_BUNDLE)
        return 0;
    ncmds = read_u32(bytes + 16u);
    sizeofcmds = read_u32(bytes + 20u);
    if (ncmds > MAX_LOAD_COMMANDS ||
        !range_valid(size, MACH_HEADER_SIZE, sizeofcmds))
        return 0;
    memset(image, 0, sizeof(*image));
    image->bytes = bytes;
    image->size = size;
    offset = MACH_HEADER_SIZE;
    end = offset + (size_t)sizeofcmds;
    for (i = 0u; i < (size_t)ncmds; ++i) {
        const uint8_t *cmd;
        uint32_t command, command_size;
        if (offset > end || end - offset < LOAD_COMMAND_SIZE) return 0;
        cmd = bytes + offset;
        command = read_u32(cmd);
        command_size = read_u32(cmd + 4u);
        if (command_size < LOAD_COMMAND_SIZE ||
            (size_t)command_size > end - offset) return 0;
        if (command == LC_SEGMENT_64) {
            uint32_t nsects;
            uint64_t vmaddr, vmsize, fileoff, filesize;
            size_t required, j;
            objc_segment *segment;
            if (command_size < SEGMENT_COMMAND_SIZE ||
                image->segment_count >= MAX_SEGMENTS) return 0;
            vmaddr = read_u64(cmd + 24u);
            vmsize = read_u64(cmd + 32u);
            fileoff = read_u64(cmd + 40u);
            filesize = read_u64(cmd + 48u);
            nsects = read_u32(cmd + 64u);
            if (filesize > vmsize || vmaddr > UINT64_MAX - vmsize ||
                fileoff > UINT64_MAX - filesize ||
                !range_valid(size, fileoff, filesize) ||
                (size_t)nsects > (SIZE_MAX - SEGMENT_COMMAND_SIZE) / SECTION_SIZE)
                return 0;
            required = SEGMENT_COMMAND_SIZE + (size_t)nsects * SECTION_SIZE;
            if (required > (size_t)command_size ||
                (size_t)nsects > MAX_SECTIONS - image->section_count)
                return 0;
            segment = &image->segments[image->segment_count++];
            segment->vm_address = vmaddr;
            segment->vm_size = vmsize;
            segment->file_offset = fileoff;
            segment->file_size = filesize;
            for (j = 0u; j < (size_t)nsects; ++j) {
                const uint8_t *raw = cmd + SEGMENT_COMMAND_SIZE + j * SECTION_SIZE;
                objc_section *section = &image->sections[image->section_count++];
                uint64_t address, section_size, section_end;
                uint64_t segment_vm_end, file_end, segment_file_end;
                uint32_t section_offset, flags, type;
                memset(section, 0, sizeof(*section));
                copy_fixed_name(section->section_name, raw);
                copy_fixed_name(section->segment_name, raw + 16u);
                address = read_u64(raw + 32u);
                section_size = read_u64(raw + 40u);
                section_offset = read_u32(raw + 48u);
                flags = read_u32(raw + 64u);
                type = flags & UINT32_C(0xFF);
                if (address > UINT64_MAX - section_size ||
                    (uint64_t)section_offset > UINT64_MAX - section_size)
                    return 0;
                section_end = address + section_size;
                segment_vm_end = vmaddr + vmsize;
                file_end = (uint64_t)section_offset + section_size;
                segment_file_end = fileoff + filesize;
                if (address < vmaddr || section_end > segment_vm_end)
                    return 0;
                if (type != S_ZEROFILL && type != S_GB_ZEROFILL &&
                    type != S_THREAD_LOCAL_ZEROFILL) {
                    if (file_end > (uint64_t)size ||
                        (uint64_t)section_offset < fileoff ||
                        file_end > segment_file_end) return 0;
                }
                section->vm_address = address;
                section->size = section_size;
                section->file_offset = section_offset;
                section->flags = flags;
            }
        }
        offset += (size_t)command_size;
    }
    return offset == end;
}
/* Only a unique translation into file-backed segment bytes is accepted. */
static int vm_to_file(const objc_image *image, uint64_t vm,
                      size_t minimum, size_t *out_offset, size_t *out_available) {
    size_t i, matches = 0u, selected_offset = 0u, selected_available = 0u;
    if (image == NULL || out_offset == NULL || out_available == NULL) return 0;
    for (i = 0u; i < image->segment_count; ++i) {
        const objc_segment *s = &image->segments[i];
        uint64_t delta, file_position, available;
        if (vm < s->vm_address) continue;
        delta = vm - s->vm_address;
        if (delta > s->file_size) continue;
        available = s->file_size - delta;
        if ((uint64_t)minimum > available ||
            s->file_offset > UINT64_MAX - delta) continue;
        file_position = s->file_offset + delta;
        if (!range_valid(image->size, file_position, available) ||
            file_position > (uint64_t)SIZE_MAX ||
            available > (uint64_t)SIZE_MAX) continue;
        selected_offset = (size_t)file_position;
        selected_available = (size_t)available;
        ++matches;
    }
    if (matches != 1u) return 0;
    *out_offset = selected_offset;
    *out_available = selected_available;
    return 1;
}
static int read_vm_u64(const objc_image *image, uint64_t vm, uint64_t *out) {
    size_t offset, available;
    if (out == NULL || !vm_to_file(image, vm, sizeof(uint64_t), &offset, &available))
        return 0;
    (void)available;
    *out = read_u64(image->bytes + offset);
    return 1;
}
static int read_vm_i32(const objc_image *image, uint64_t vm, int32_t *out) {
    uint32_t raw;
    size_t offset, available;
    if (out == NULL || !vm_to_file(image, vm, sizeof(uint32_t), &offset, &available))
        return 0;
    (void)available;
    raw = read_u32(image->bytes + offset);
    memcpy(out, &raw, sizeof(raw));
    return 1;
}
static int relative_address(uint64_t field, int32_t delta, uint64_t *out) {
    if (out == NULL) return 0;
    if (delta >= 0) {
        uint64_t amount = (uint64_t)(uint32_t)delta;
        if (field > UINT64_MAX - amount) return 0;
        *out = field + amount;
    } else {
        uint64_t amount = (uint64_t)(-(int64_t)delta);
        if (field < amount) return 0;
        *out = field - amount;
    }
    return *out != 0u;
}
static int read_vm_string(const objc_image *image, uint64_t vm,
                          char out[XB9_OBJC_METADATA_NAME_CAPACITY]) {
    size_t offset, available, i, limit;
    if (vm == 0u || !vm_to_file(image, vm, 1u, &offset, &available)) return 0;
    limit = available < XB9_OBJC_METADATA_NAME_CAPACITY
        ? available : XB9_OBJC_METADATA_NAME_CAPACITY;
    for (i = 0u; i < limit; ++i) {
        uint8_t ch = image->bytes[offset + i];
        if (ch == 0u) {
            if (i == 0u) return 0;
            out[i] = '\0';
            return 1;
        }
        out[i] = (char)ch;
    }
    out[0] = '\0';
    return 0;
}
static size_t classlist_count(const objc_image *image) {
    size_t i, count = 0u;
    for (i = 0u; i < image->section_count; ++i)
        if (strcmp(image->sections[i].section_name, "__objc_classlist") == 0)
            ++count;
    return count;
}
static const objc_section *classlist_at(const objc_image *image, size_t ordinal) {
    size_t i, current = 0u;
    for (i = 0u; i < image->section_count; ++i) {
        if (strcmp(image->sections[i].section_name, "__objc_classlist") == 0) {
            if (current == ordinal) return &image->sections[i];
            ++current;
        }
    }
    return NULL;
}
/* Returns 1 on success, 0 on malformed data, -1 for a format not followed,
 * and -2 for caller/internal capacity exhaustion. */
static int parse_methods(const objc_image *image, uint64_t list_vm,
                         xb9_objc_metadata_method *methods, size_t capacity,
                         size_t *inout_count) {
    uint32_t flags, count, entry_size;
    size_t list_offset, available, i;
    int relative, direct;
    if (!vm_to_file(image, list_vm, METHOD_HEADER_SIZE, &list_offset, &available))
        return 0;
    flags = read_u32(image->bytes + list_offset);
    count = read_u32(image->bytes + list_offset + 4u);
    relative = (flags & METHOD_RELATIVE) != 0u;
    direct = (flags & METHOD_DIRECT_SELECTORS) != 0u;
    entry_size = flags & METHOD_ENTSIZE_MASK;
    if ((flags & METHOD_ARRAY) != 0u) return -1;
    if (entry_size < (relative ? 12u : 24u) ||
        count > XB9_OBJC_METADATA_MAX_METHODS ||
        (size_t)count > SIZE_MAX / (size_t)entry_size ||
        (size_t)count * (size_t)entry_size > available - METHOD_HEADER_SIZE)
        return 0;
    if (*inout_count > capacity || (size_t)count > capacity - *inout_count ||
        *inout_count > XB9_OBJC_METADATA_MAX_METHODS ||
        (size_t)count > XB9_OBJC_METADATA_MAX_METHODS - *inout_count)
        return -2;
    if (list_vm > UINT64_MAX - METHOD_HEADER_SIZE -
        (uint64_t)count * entry_size) return 0;
    for (i = 0u; i < (size_t)count; ++i) {
        uint64_t entry = list_vm + METHOD_HEADER_SIZE + (uint64_t)i * entry_size;
        uint64_t name_vm, types_vm, imp_vm;
        xb9_objc_metadata_method *method = &methods[*inout_count + i];
        memset(method, 0, sizeof(*method));
        method->entry_vm_address = entry;
        method->relative_entry = (uint8_t)(relative != 0);
        if (relative) {
            int32_t name_delta, types_delta, imp_delta;
            if (entry > UINT64_MAX - 8u) return 0;
            if (!read_vm_i32(image, entry, &name_delta) ||
                !read_vm_i32(image, entry + 4u, &types_delta) ||
                !read_vm_i32(image, entry + 8u, &imp_delta) ||
                !relative_address(entry, name_delta, &name_vm) ||
                !relative_address(entry + 4u, types_delta, &types_vm) ||
                !relative_address(entry + 8u, imp_delta, &imp_vm))
                return 0;
            if (!direct && !read_vm_u64(image, name_vm, &name_vm)) return 0;
        } else {
            if (entry > UINT64_MAX - 16u ||
                !read_vm_u64(image, entry, &name_vm) ||
                !read_vm_u64(image, entry + 8u, &types_vm) ||
                !read_vm_u64(image, entry + 16u, &imp_vm)) return 0;
        }
        if (imp_vm == 0u ||
            !read_vm_string(image, name_vm, method->selector) ||
            !read_vm_string(image, types_vm, method->type_encoding))
            return 0;
        method->selector_vm_address = name_vm;
        method->implementation_vm_address = imp_vm;
    }
    *inout_count += (size_t)count;
    return 1;
}
static xb9_objc_metadata_status inspect_image(
    const objc_image *image, xb9_objc_metadata_class *classes,
    size_t class_capacity, size_t *class_count,
    xb9_objc_metadata_method *methods, size_t method_capacity,
    size_t *method_count) {
    size_t nlists = classlist_count(image), section_index;
    size_t total_classes = 0u, total_methods = 0u;
    for (section_index = 0u; section_index < nlists; ++section_index) {
        const objc_section *section = classlist_at(image, section_index);
        size_t section_offset, available, entries, i;
        uint32_t section_type;
        if (section == NULL) return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        section_type = section->flags & UINT32_C(0xFF);
        if (section_type == S_ZEROFILL || section_type == S_GB_ZEROFILL ||
            section_type == S_THREAD_LOCAL_ZEROFILL ||
            section->size % sizeof(uint64_t) != 0u ||
            section->size > (uint64_t)SIZE_MAX ||
            !range_valid(image->size, section->file_offset, section->size) ||
            !vm_to_file(image, section->vm_address, (size_t)section->size,
                        &section_offset, &available) ||
            section_offset != (size_t)section->file_offset)
            return XB9_OBJC_METADATA_MALFORMED_IMAGE;
        (void)available;
        entries = (size_t)(section->size / sizeof(uint64_t));
        if (entries > XB9_OBJC_METADATA_MAX_CLASSES - total_classes)
            return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
        for (i = 0u; i < entries; ++i) {
            uint64_t class_vm = read_u64(
                image->bytes + section_offset + i * sizeof(uint64_t));
            uint64_t super_vm, data_bits, ro_vm, name_vm, methods_vm;
            size_t class_offset, available_class, previous;
            xb9_objc_metadata_class *record;
            int method_result;
            if (class_vm == 0u ||
                !vm_to_file(image, class_vm, CLASS_SIZE,
                            &class_offset, &available_class))
                return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
            (void)available_class;
            for (previous = 0u; previous < total_classes; ++previous)
                if (classes[previous].class_vm_address == class_vm)
                    return XB9_OBJC_METADATA_MALFORMED_IMAGE;
            super_vm = read_u64(image->bytes + class_offset + 8u);
            data_bits = read_u64(image->bytes + class_offset + 32u);
            ro_vm = data_bits & FAST_DATA_MASK;
            if (ro_vm == 0u ||
                !vm_to_file(image, ro_vm, CLASS_RO_SIZE,
                            &class_offset, &available_class))
                return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
            name_vm = read_u64(image->bytes + class_offset + 24u);
            methods_vm = read_u64(image->bytes + class_offset + 32u);
            if (total_classes >= class_capacity)
                return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
            record = &classes[total_classes];
            memset(record, 0, sizeof(*record));
            if (!read_vm_string(image, name_vm, record->name))
                return XB9_OBJC_METADATA_MALFORMED_IMAGE;
            record->class_vm_address = class_vm;
            record->superclass_vm_address = super_vm;
            record->first_method = total_methods;
            if (methods_vm != 0u) {
                method_result = parse_methods(image, methods_vm, methods,
                                               method_capacity, &total_methods);
                if (method_result == -2)
                    return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
                if (method_result == -1)
                    return XB9_OBJC_METADATA_UNSUPPORTED_FORMAT;
                if (method_result == 0)
                    return XB9_OBJC_METADATA_MALFORMED_IMAGE;
            }
            record->method_count = total_methods - record->first_method;
            ++total_classes;
        }
    }
    *class_count = total_classes;
    *method_count = total_methods;
    return XB9_OBJC_METADATA_OK;
}
xb9_objc_metadata_status xb9_objc_metadata_inspect_macho(
    const uint8_t *slice_bytes, size_t slice_size,
    xb9_objc_metadata_class *classes, size_t class_capacity,
    size_t *class_count, xb9_objc_metadata_method *methods,
    size_t method_capacity, size_t *method_count) {
    objc_image image;
    xb9_objc_metadata_class *staged_classes;
    xb9_objc_metadata_method *staged_methods;
    size_t staged_class_count = 0u, staged_method_count = 0u;
    xb9_objc_metadata_status status;
    if (class_count == NULL || method_count == NULL)
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    *class_count = 0u;
    *method_count = 0u;
    if (slice_bytes == NULL ||
        (class_capacity != 0u && classes == NULL) ||
        (method_capacity != 0u && methods == NULL))
        return XB9_OBJC_METADATA_INVALID_ARGUMENT;
    if (class_capacity > XB9_OBJC_METADATA_MAX_CLASSES ||
        method_capacity > XB9_OBJC_METADATA_MAX_METHODS)
        return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
    if (!parse_image(slice_bytes, slice_size, &image))
        return XB9_OBJC_METADATA_MALFORMED_IMAGE;
    staged_classes = (xb9_objc_metadata_class *)calloc(
        XB9_OBJC_METADATA_MAX_CLASSES, sizeof(*staged_classes));
    staged_methods = (xb9_objc_metadata_method *)calloc(
        XB9_OBJC_METADATA_MAX_METHODS, sizeof(*staged_methods));
    if (staged_classes == NULL || staged_methods == NULL) {
        free(staged_classes);
        free(staged_methods);
        return XB9_OBJC_METADATA_CAPACITY_EXCEEDED;
    }
    status = inspect_image(&image, staged_classes, class_capacity,
                           &staged_class_count, staged_methods, method_capacity,
                           &staged_method_count);
    if (status == XB9_OBJC_METADATA_OK) {
        if (staged_class_count != 0u)
            memcpy(classes, staged_classes,
                   staged_class_count * sizeof(*staged_classes));
        if (staged_method_count != 0u)
            memcpy(methods, staged_methods,
                   staged_method_count * sizeof(*staged_methods));
        *class_count = staged_class_count;
        *method_count = staged_method_count;
    }
    free(staged_classes);
    free(staged_methods);
    return status;
}
const char *xb9_objc_metadata_status_name(xb9_objc_metadata_status status) {
    switch (status) {
    case XB9_OBJC_METADATA_OK: return "ok";
    case XB9_OBJC_METADATA_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_OBJC_METADATA_MALFORMED_IMAGE: return "malformed_image";
    case XB9_OBJC_METADATA_UNSUPPORTED_FORMAT: return "unsupported_format";
    case XB9_OBJC_METADATA_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
