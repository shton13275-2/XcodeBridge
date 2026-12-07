#include "macho_chained_fixups.h"

#include <string.h>

#define XB_DYLD_CHAINED_IMPORT UINT32_C(1)
#define XB_DYLD_CHAINED_IMPORT_ADDEND UINT32_C(2)
#define XB_DYLD_CHAINED_IMPORT_ADDEND64 UINT32_C(3)
#define XB_DYLD_CHAINED_PTR_64_OFFSET UINT16_C(6)
#define XB_DYLD_CHAINED_PTR_START_NONE UINT16_C(0xFFFF)
#define XB_DYLD_CHAINED_PTR_START_MULTI UINT16_C(0x8000)
#define XB_CHAINED_POINTER_BIND_BIT (UINT64_C(1) << 63u)
#define XB_CHAINED_POINTER_NEXT_MASK UINT64_C(0xFFF)
#define XB_CHAINED_POINTER_NEXT_SHIFT 51u
#define XB_CHAINED_POINTER_TARGET_MASK ((UINT64_C(1) << 36u) - 1u)
#define XB_CHAINED_POINTER_BIND_RESERVED_MASK UINT64_C(0x0007FFFF00000000)
#define XB_CHAINED_POINTER_REBASE_RESERVED_MASK UINT64_C(0x0007F00000000000)
#define XB_CHAINED_PAGE_SIZE UINT16_C(4096)
#define XB_CHAINED_POINTER_SIZE UINT64_C(8)
#define XB_CHAINED_POINTER_STRIDE UINT64_C(4)

static uint16_t xb_read_u16(const uint8_t *bytes) {
    return (uint16_t)((uint16_t)bytes[0] |
                      ((uint16_t)bytes[1] << 8u));
}

static uint32_t xb_read_u32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8u) |
           ((uint32_t)bytes[2] << 16u) |
           ((uint32_t)bytes[3] << 24u);
}

static uint64_t xb_read_u64(const uint8_t *bytes) {
    return (uint64_t)xb_read_u32(bytes) |
           ((uint64_t)xb_read_u32(bytes + 4u) << 32u);
}

static int xb_range(size_t total, uint64_t offset, uint64_t length) {
    return offset <= (uint64_t)total &&
           length <= (uint64_t)total - offset;
}

static int xb_overlap(
    uint64_t left_offset, uint64_t left_size,
    uint64_t right_offset, uint64_t right_size) {
    if (left_size == 0u || right_size == 0u) return 0;
    return left_offset < right_offset + right_size &&
           right_offset < left_offset + left_size;
}

static int xb_target_is_mapped(
    const xb_chained_segment_layout *segments,
    size_t segment_count,
    uint64_t target_vm) {
    size_t i;
    for (i = 0u; i < segment_count; ++i) {
        if (target_vm >= segments[i].vm_address &&
            target_vm - segments[i].vm_address < segments[i].vm_size)
            return 1;
    }
    return 0;
}

typedef struct xb_chained_import_info {
    int32_t library_ordinal;
    uint32_t name_offset;
    uint16_t name_length;
    int64_t addend;
} xb_chained_import_info;

static size_t xb_import_record_size(uint32_t imports_format) {
    switch (imports_format) {
    case XB_DYLD_CHAINED_IMPORT: return 4u;
    case XB_DYLD_CHAINED_IMPORT_ADDEND: return 8u;
    case XB_DYLD_CHAINED_IMPORT_ADDEND64: return 16u;
    default: return 0u;
    }
}

static int64_t xb_sign_extend_u32(uint32_t value) {
    if (value <= (uint32_t)INT32_MAX) return (int64_t)value;
    return -(int64_t)((uint64_t)UINT32_MAX - value + 1u);
}

static int64_t xb_sign_extend_u64(uint64_t value) {
    uint64_t magnitude;
    if (value <= (uint64_t)INT64_MAX) return (int64_t)value;
    magnitude = (~value) + 1u;
    if (magnitude == (UINT64_C(1) << 63u)) return INT64_MIN;
    return -(int64_t)magnitude;
}

static xb_chained_fixups_status xb_decode_import(
    const uint8_t *payload,
    size_t payload_size,
    uint32_t imports_offset,
    uint32_t imports_count,
    uint32_t imports_format,
    uint32_t symbols_offset,
    size_t dependency_count,
    uint32_t import_index,
    xb_chained_import_info *out_info) {
    size_t record_size = xb_import_record_size(imports_format);
    uint64_t import_bytes, symbols_size, cursor;
    const uint8_t *record;
    uint32_t packed, name_offset, weak_import;
    int32_t library_ordinal;
    int64_t addend = 0;
    size_t name_length = 0u;

    if (out_info == NULL || record_size == 0u)
        return XB_CHAINED_FIXUPS_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
    if (import_index >= imports_count ||
        imports_count > XB_CHAINED_FIXUPS_MAX_IMPORTS ||
        imports_offset < 28u || symbols_offset < 28u ||
        symbols_offset > payload_size)
        return XB_CHAINED_FIXUPS_MALFORMED;

    import_bytes = (uint64_t)imports_count * (uint64_t)record_size;
    if (!xb_range(payload_size, imports_offset, import_bytes) ||
        (uint64_t)symbols_offset <
            (uint64_t)imports_offset + import_bytes)
        return XB_CHAINED_FIXUPS_MALFORMED;

    record = payload + imports_offset + (size_t)import_index * record_size;
    packed = xb_read_u32(record);
    if (imports_format == XB_DYLD_CHAINED_IMPORT ||
        imports_format == XB_DYLD_CHAINED_IMPORT_ADDEND) {
        uint32_t ordinal_byte = packed & UINT32_C(0xFF);
        library_ordinal = (ordinal_byte & UINT32_C(0x80)) != 0u
            ? (int32_t)ordinal_byte - 256
            : (int32_t)ordinal_byte;
        weak_import = (packed >> 8u) & 1u;
        name_offset = packed >> 9u;
        if (imports_format == XB_DYLD_CHAINED_IMPORT_ADDEND)
            addend = xb_sign_extend_u32(xb_read_u32(record + 4u));
    } else {
        uint32_t ordinal_word = packed & UINT32_C(0xFFFF);
        if ((packed & UINT32_C(0xFFFE0000)) != 0u)
            return XB_CHAINED_FIXUPS_MALFORMED;
        library_ordinal = (ordinal_word & UINT32_C(0x8000)) != 0u
            ? (int32_t)ordinal_word - 65536
            : (int32_t)ordinal_word;
        weak_import = (packed >> 16u) & 1u;
        name_offset = xb_read_u32(record + 4u);
        addend = xb_sign_extend_u64(xb_read_u64(record + 8u));
    }

    if (weak_import != 0u || library_ordinal < 0)
        return XB_CHAINED_FIXUPS_UNSUPPORTED;
    if (library_ordinal > 0 &&
        (size_t)library_ordinal > dependency_count)
        return XB_CHAINED_FIXUPS_MALFORMED;

    symbols_size = (uint64_t)payload_size - symbols_offset;
    if ((uint64_t)name_offset >= symbols_size)
        return XB_CHAINED_FIXUPS_MALFORMED;
    cursor = (uint64_t)symbols_offset + name_offset;
    while (cursor < (uint64_t)payload_size &&
           payload[(size_t)cursor] != 0u &&
           name_length < XB_CHAINED_FIXUPS_MAX_SYMBOL_NAME) {
        ++cursor;
        ++name_length;
    }
    if (cursor >= (uint64_t)payload_size ||
        payload[(size_t)cursor] != 0u || name_length == 0u)
        return name_length == XB_CHAINED_FIXUPS_MAX_SYMBOL_NAME
            ? XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED
            : XB_CHAINED_FIXUPS_MALFORMED;

    out_info->library_ordinal = library_ordinal;
    out_info->name_offset = name_offset;
    out_info->name_length = (uint16_t)name_length;
    out_info->addend = addend;
    return XB_CHAINED_FIXUPS_OK;
}

static xb_chained_fixups_status xb_validate_imports(
    const uint8_t *payload,
    size_t payload_size,
    uint32_t imports_offset,
    uint32_t imports_count,
    uint32_t imports_format,
    uint32_t symbols_offset,
    size_t dependency_count,
    uint64_t *out_import_end) {
    size_t record_size;
    uint64_t import_bytes;
    uint64_t import_end;
    uint32_t i;

    if (imports_count > XB_CHAINED_FIXUPS_MAX_IMPORTS)
        return XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED;

    switch (imports_format) {
    case XB_DYLD_CHAINED_IMPORT:
        record_size = 4u;
        break;
    case XB_DYLD_CHAINED_IMPORT_ADDEND:
        record_size = 8u;
        break;
    case XB_DYLD_CHAINED_IMPORT_ADDEND64:
        record_size = 16u;
        break;
    default:
        return XB_CHAINED_FIXUPS_UNSUPPORTED;
    }

    if (imports_count == 0u) {
        *out_import_end = 0u;
        if (symbols_offset != 0u &&
            (symbols_offset < 28u || symbols_offset > payload_size))
            return XB_CHAINED_FIXUPS_MALFORMED;
        return XB_CHAINED_FIXUPS_OK;
    }

    if (imports_offset < 28u || symbols_offset < 28u ||
        symbols_offset > payload_size)
        return XB_CHAINED_FIXUPS_MALFORMED;

    import_bytes = (uint64_t)imports_count * (uint64_t)record_size;
    if (!xb_range(payload_size, imports_offset, import_bytes))
        return XB_CHAINED_FIXUPS_MALFORMED;
    import_end = (uint64_t)imports_offset + import_bytes;
    if (symbols_offset < import_end)
        return XB_CHAINED_FIXUPS_MALFORMED;

    for (i = 0u; i < imports_count; ++i) {
        const uint8_t *record =
                for (i = 0u; i < imports_count; ++i) {
        xb_chained_import_info info;
        xb_chained_fixups_status status = xb_decode_import(
            payload, payload_size, imports_offset, imports_count,
            imports_format, symbols_offset, dependency_count, i, &info);
        if (status != XB_CHAINED_FIXUPS_OK) return status;
    }
static xb_chained_fixups_status xb_scan_chain_page(
    const uint8_t *file_bytes,
    size_t file_size,
    const xb_chained_segment_layout *segment,
    const xb_chained_segment_layout *segments,
    size_t segment_count,
    uint64_t page_index,
    uint16_t page_size,
    uint16_t page_start,
    uint64_t preferred_base,
    uint32_t import_count,
    xb_chained_fixups_summary *summary) {
    uint64_t page_base;
    uint64_t offset = page_start;
    uint64_t step_limit = (uint64_t)page_size / XB_CHAINED_POINTER_STRIDE;
    uint64_t steps;

    if (page_index > UINT64_MAX / page_size)
        return XB_CHAINED_FIXUPS_MALFORMED;
    page_base = page_index * page_size;

    for (steps = 0u; steps < step_limit; ++steps) {
        uint64_t segment_offset;
        uint64_t file_offset;
        uint64_t word;
        uint64_t next;
        int is_bind;

        if (offset > (uint64_t)page_size - XB_CHAINED_POINTER_SIZE ||
            page_base > UINT64_MAX - offset)
            return XB_CHAINED_FIXUPS_MALFORMED;
        segment_offset = page_base + offset;
        if (segment_offset > segment->vm_size ||
            XB_CHAINED_POINTER_SIZE > segment->vm_size - segment_offset ||
            segment_offset > segment->file_size ||
            XB_CHAINED_POINTER_SIZE > segment->file_size - segment_offset ||
            segment->file_offset > UINT64_MAX - segment_offset)
            return XB_CHAINED_FIXUPS_MALFORMED;
        file_offset = segment->file_offset + segment_offset;
        if (!xb_range(file_size, file_offset, XB_CHAINED_POINTER_SIZE))
            return XB_CHAINED_FIXUPS_MALFORMED;

        word = xb_read_u64(file_bytes + (size_t)file_offset);
        is_bind = (word & XB_CHAINED_POINTER_BIND_BIT) != 0u;
        next = (word >> XB_CHAINED_POINTER_NEXT_SHIFT) &
               XB_CHAINED_POINTER_NEXT_MASK;

        if (is_bind) {
            uint32_t import_index = (uint32_t)(word & UINT64_C(0xFFFFFF));
            if ((word & XB_CHAINED_POINTER_BIND_RESERVED_MASK) != 0u ||
                import_index >= import_count)
                return XB_CHAINED_FIXUPS_MALFORMED;
            ++summary->bind_count;
        } else {
            uint64_t target_offset = word & XB_CHAINED_POINTER_TARGET_MASK;
            uint64_t high8 = (word >> 36u) & UINT64_C(0xFF);
            uint64_t target_vm;
            if ((word & XB_CHAINED_POINTER_REBASE_RESERVED_MASK) != 0u ||
                preferred_base > UINT64_MAX - target_offset)
                return XB_CHAINED_FIXUPS_MALFORMED;
            if (high8 != 0u)
                return XB_CHAINED_FIXUPS_UNSUPPORTED;
            target_vm = preferred_base + target_offset;
            if (!xb_target_is_mapped(segments, segment_count, target_vm))
                return XB_CHAINED_FIXUPS_MALFORMED;
            ++summary->rebase_count;
        }

        ++summary->pointer_count;
        if (summary->pointer_count > XB_CHAINED_FIXUPS_MAX_POINTERS)
            return XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED;

        if (next == 0u) return XB_CHAINED_FIXUPS_OK;
        if (next < 2u)
            return XB_CHAINED_FIXUPS_MALFORMED;
        {
            uint64_t delta = next * XB_CHAINED_POINTER_STRIDE;
            if (delta > (uint64_t)page_size - offset)
                return XB_CHAINED_FIXUPS_MALFORMED;
            offset += delta;
        }
    }
    return XB_CHAINED_FIXUPS_MALFORMED;
}

xb_chained_fixups_status xb_macho_validate_chained_fixups(
    const uint8_t *file_bytes,
    size_t file_size,
    uint32_t payload_offset,
    uint32_t payload_size,
    const xb_chained_segment_layout *segments,
    size_t segment_count,
    uint64_t preferred_base,
    size_t dependency_count,
    xb_chained_fixups_summary *out_summary) {
    const uint8_t *payload;
    uint32_t starts_offset, imports_offset, symbols_offset;
    uint32_t imports_count, imports_format, symbols_format;
    uint32_t starts_segment_count;
    uint64_t starts_header_size, starts_header_end;
    uint64_t import_end = 0u;
    uint64_t record_offsets[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    uint64_t record_sizes[XB_CHAINED_FIXUPS_MAX_SEGMENTS];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;
    size_t i;

    if (out_summary == NULL) return XB_CHAINED_FIXUPS_INVALID_ARGUMENT;
    memset(out_summary, 0, sizeof(*out_summary));
    memset(&summary, 0, sizeof(summary));
    if (file_bytes == NULL || segments == NULL || segment_count == 0u ||
        segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS ||
        payload_size < 28u || payload_size > XB_CHAINED_FIXUPS_MAX_PAYLOAD ||
        !xb_range(file_size, payload_offset, payload_size))
        return XB_CHAINED_FIXUPS_INVALID_ARGUMENT;

    payload = file_bytes + payload_offset;
    if (xb_read_u32(payload) != 0u)
        return XB_CHAINED_FIXUPS_UNSUPPORTED;
    starts_offset = xb_read_u32(payload + 4u);
    imports_offset = xb_read_u32(payload + 8u);
    symbols_offset = xb_read_u32(payload + 12u);
    imports_count = xb_read_u32(payload + 16u);
    imports_format = xb_read_u32(payload + 20u);
    symbols_format = xb_read_u32(payload + 24u);

    if (symbols_format != 0u) return XB_CHAINED_FIXUPS_UNSUPPORTED;
    if (starts_offset < 28u ||
        !xb_range(payload_size, starts_offset, 4u))
        return XB_CHAINED_FIXUPS_MALFORMED;
    starts_segment_count = xb_read_u32(payload + starts_offset);
    if ((size_t)starts_segment_count != segment_count)
        return XB_CHAINED_FIXUPS_MALFORMED;
    if (starts_segment_count > XB_CHAINED_FIXUPS_MAX_SEGMENTS)
        return XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED;

    starts_header_size = 4u + (uint64_t)starts_segment_count * 4u;
    if (!xb_range(payload_size, starts_offset, starts_header_size))
        return XB_CHAINED_FIXUPS_MALFORMED;
    starts_header_end = (uint64_t)starts_offset + starts_header_size;

    status = xb_validate_imports(
        payload, payload_size, imports_offset, imports_count,
        imports_format, symbols_offset, dependency_count, &import_end);
    if (status != XB_CHAINED_FIXUPS_OK) return status;
    if (imports_count != 0u &&
        ((uint64_t)symbols_offset < starts_header_end ||
         xb_overlap(starts_offset, starts_header_size,
                    imports_offset,
                    (uint64_t)imports_count *
                    (imports_format == XB_DYLD_CHAINED_IMPORT ? 4u :
                     imports_format == XB_DYLD_CHAINED_IMPORT_ADDEND ? 8u : 16u))))
        return XB_CHAINED_FIXUPS_MALFORMED;

    summary.import_count = imports_count;
    summary.segment_count = starts_segment_count;
    for (i = 0u; i < segment_count; ++i) {
        uint32_t relative = xb_read_u32(
            payload + starts_offset + 4u + i * 4u);
        uint64_t record_offset;
        uint32_t record_size;
        uint16_t page_size, pointer_format, page_count;
        uint64_t expected_segment_offset;
        size_t page_index;

        record_offsets[i] = 0u;
        record_sizes[i] = 0u;
        if (relative == 0u) continue;
        if ((uint64_t)starts_offset > UINT64_MAX - relative)
            return XB_CHAINED_FIXUPS_MALFORMED;
        record_offset = (uint64_t)starts_offset + relative;
        if (record_offset < starts_header_end ||
            !xb_range(payload_size, record_offset, 22u))
            return XB_CHAINED_FIXUPS_MALFORMED;
        record_size = xb_read_u32(payload + (size_t)record_offset);
        if (record_size < 22u ||
            !xb_range(payload_size, record_offset, record_size))
            return XB_CHAINED_FIXUPS_MALFORMED;
        page_size = xb_read_u16(payload + (size_t)record_offset + 4u);
        pointer_format = xb_read_u16(payload + (size_t)record_offset + 6u);
        page_count = xb_read_u16(payload + (size_t)record_offset + 20u);
        if (page_size != XB_CHAINED_PAGE_SIZE ||
            pointer_format != XB_DYLD_CHAINED_PTR_64_OFFSET)
            return XB_CHAINED_FIXUPS_UNSUPPORTED;
        if (segments[i].vm_address < preferred_base)
            return XB_CHAINED_FIXUPS_MALFORMED;
        expected_segment_offset = segments[i].vm_address - preferred_base;
        if (xb_read_u64(payload + (size_t)record_offset + 8u) !=
                expected_segment_offset ||
            xb_read_u32(payload + (size_t)record_offset + 16u) != 0u ||
            (uint64_t)page_count * page_size > segments[i].vm_size ||
            22u + (uint64_t)page_count * 2u > record_size)
            return XB_CHAINED_FIXUPS_MALFORMED;

        record_offsets[i] = record_offset;
        record_sizes[i] = record_size;
        if (xb_overlap(starts_offset, starts_header_size,
                       record_offset, record_size))
            return XB_CHAINED_FIXUPS_MALFORMED;
        if (imports_count != 0u &&
            (xb_overlap(imports_offset,
                        import_end - imports_offset,
                        record_offset, record_size) ||
             xb_overlap(symbols_offset,
                        (uint64_t)payload_size - symbols_offset,
                        record_offset, record_size)))
            return XB_CHAINED_FIXUPS_MALFORMED;
        for (size_t prior = 0u; prior < i; ++prior) {
            if (record_sizes[prior] != 0u &&
                xb_overlap(record_offsets[prior], record_sizes[prior],
                           record_offset, record_size))
                return XB_CHAINED_FIXUPS_MALFORMED;
        }

        for (page_index = 0u; page_index < page_count; ++page_index) {
            uint16_t page_start = xb_read_u16(
                payload + (size_t)record_offset + 22u + page_index * 2u);
            if (page_start == XB_DYLD_CHAINED_PTR_START_NONE) continue;
            if ((page_start & XB_DYLD_CHAINED_PTR_START_MULTI) != 0u)
                return XB_CHAINED_FIXUPS_UNSUPPORTED;
            if ((uint64_t)page_start >
                    (uint64_t)page_size - XB_CHAINED_POINTER_SIZE ||
                ((uint64_t)page_start % XB_CHAINED_POINTER_STRIDE) != 0u)
                return XB_CHAINED_FIXUPS_MALFORMED;
            status = xb_scan_chain_page(
                file_bytes, file_size, &segments[i], segments,
                segment_count, (uint64_t)page_index, page_size, page_start,
                preferred_base, imports_count, &summary);
            if (status != XB_CHAINED_FIXUPS_OK) return status;
        }
    }

    if (imports_count != 0u) {
        if (xb_overlap(starts_offset,
                       starts_header_end - starts_offset,
                       imports_offset, import_end - imports_offset) ||
            xb_overlap(starts_offset,
                       starts_header_end - starts_offset,
                       symbols_offset,
                       (uint64_t)payload_size - symbols_offset))
            return XB_CHAINED_FIXUPS_MALFORMED;
    }

    *out_summary = summary;
    return XB_CHAINED_FIXUPS_OK;
}

xb_chained_fixups_status xb_macho_collect_chained_fixups(
    const uint8_t *file_bytes,
    size_t file_size,
    uint32_t payload_offset,
    uint32_t payload_size,
    const xb_chained_segment_layout *segments,
    size_t segment_count,
    uint64_t preferred_base,
    size_t dependency_count,
    xb_chained_fixup_intent *out_intents,
    size_t intent_capacity,
    size_t *out_intent_count,
    xb_chained_fixups_summary *out_summary) {
    xb_chained_fixups_summary summary;
    const uint8_t *payload;
    uint32_t starts_offset, imports_offset, imports_count;
    uint32_t imports_format, symbols_offset, starts_segment_count;
    size_t count = 0u, i;
    xb_chained_fixups_status status;

    if (out_intent_count == NULL || out_summary == NULL)
        return XB_CHAINED_FIXUPS_INVALID_ARGUMENT;
    *out_intent_count = 0u;
    memset(out_summary, 0, sizeof(*out_summary));
    status = xb_macho_validate_chained_fixups(
        file_bytes, file_size, payload_offset, payload_size,
        segments, segment_count, preferred_base, dependency_count, &summary);
    if (status != XB_CHAINED_FIXUPS_OK) return status;
    if ((summary.pointer_count != 0u && out_intents == NULL) ||
        (size_t)summary.pointer_count > intent_capacity)
        return XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED;

    payload = file_bytes + payload_offset;
    starts_offset = xb_read_u32(payload + 4u);
    imports_offset = xb_read_u32(payload + 8u);
    symbols_offset = xb_read_u32(payload + 12u);
    imports_count = xb_read_u32(payload + 16u);
    imports_format = xb_read_u32(payload + 20u);
    starts_segment_count = xb_read_u32(payload + starts_offset);

    for (i = 0u; i < segment_count; ++i) {
        uint32_t relative = xb_read_u32(
            payload + starts_offset + 4u + i * 4u);
        uint64_t record_offset;
        uint16_t page_size, page_count;
        size_t page_index;

        if (relative == 0u) continue;
        record_offset = (uint64_t)starts_offset + relative;
        page_size = xb_read_u16(payload + (size_t)record_offset + 4u);
        page_count = xb_read_u16(payload + (size_t)record_offset + 20u);

        for (page_index = 0u; page_index < page_count; ++page_index) {
            uint16_t page_start = xb_read_u16(
                payload + (size_t)record_offset + 22u + page_index * 2u);
            uint64_t offset, step_limit, steps;
            if (page_start == XB_DYLD_CHAINED_PTR_START_NONE) continue;
            offset = page_start;
            step_limit = (uint64_t)page_size / XB_CHAINED_POINTER_STRIDE;
            for (steps = 0u; steps < step_limit; ++steps) {
                uint64_t segment_offset =
                    (uint64_t)page_index * page_size + offset;
                uint64_t file_offset = segments[i].file_offset +
                                       segment_offset;
                uint64_t word = xb_read_u64(
                    file_bytes + (size_t)file_offset);
                uint64_t next =
                    (word >> XB_CHAINED_POINTER_NEXT_SHIFT) &
                    XB_CHAINED_POINTER_NEXT_MASK;
                xb_chained_fixup_intent *intent;
                if (count >= intent_capacity || out_intents == NULL) {
                    *out_intent_count = 0u;
                    return XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED;
                }
                intent = &out_intents[count++];

                memset(intent, 0, sizeof(*intent));
                intent->segment_index = (uint32_t)i;
                intent->segment_offset = segment_offset;
                if ((word & XB_CHAINED_POINTER_BIND_BIT) != 0u) {
                    xb_chained_import_info import_info;
                    uint32_t raw_pointer_addend =
                        (uint32_t)((word >> 24u) & UINT64_C(0xFF));
                    xb_chained_fixups_status import_status;
                    intent->kind = (uint8_t)XB_CHAINED_FIXUP_BIND;
                    intent->import_index =
                        (uint32_t)(word & UINT64_C(0xFFFFFF));
                    intent->pointer_addend =
                        (raw_pointer_addend & UINT32_C(0x80)) != 0u
                            ? (int64_t)raw_pointer_addend - 256
                            : (int64_t)raw_pointer_addend;
                    import_status = xb_decode_import(
                        payload, payload_size, imports_offset, imports_count,
                        imports_format, symbols_offset, dependency_count,
                        intent->import_index, &import_info);
                    if (import_status != XB_CHAINED_FIXUPS_OK) {
                        *out_intent_count = 0u;
                        return import_status;
                    }
                    intent->library_ordinal = import_info.library_ordinal;
                    intent->import_addend = import_info.addend;
                    intent->symbol_name_length = import_info.name_length;
                    intent->symbol_name_file_offset =
                        (uint64_t)payload_offset + symbols_offset +
                        import_info.name_offset;
                } else {
                    intent->kind = (uint8_t)XB_CHAINED_FIXUP_REBASE;
                    intent->target_offset =
                        word & XB_CHAINED_POINTER_TARGET_MASK;
                }
                if (next == 0u) break;
                offset += next * XB_CHAINED_POINTER_STRIDE;
            }
        }
    }

    if (count != (size_t)summary.pointer_count ||
        starts_segment_count != summary.segment_count ||
        imports_count != summary.import_count) {
        *out_intent_count = 0u;
        return XB_CHAINED_FIXUPS_MALFORMED;
    }
    *out_intent_count = count;
    *out_summary = summary;
    return XB_CHAINED_FIXUPS_OK;
}

const char *xb_chained_fixups_status_name(xb_chained_fixups_status status) {
    switch (status) {
    case XB_CHAINED_FIXUPS_OK: return "ok";
    case XB_CHAINED_FIXUPS_INVALID_ARGUMENT: return "invalid_argument";
    case XB_CHAINED_FIXUPS_MALFORMED: return "malformed";
    case XB_CHAINED_FIXUPS_UNSUPPORTED: return "unsupported";
    case XB_CHAINED_FIXUPS_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
