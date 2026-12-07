#include "macho_chained_fixups.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FILE_SIZE 0x4000u
#define PAYLOAD_OFFSET 0x3100u
#define PAYLOAD_SIZE 76u
#define PREFERRED_BASE UINT64_C(0x100000000)

static void put16(uint8_t *bytes, size_t offset, uint16_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8u);
}

static void put32(uint8_t *bytes, size_t offset, uint32_t value) {
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8u);
    bytes[offset + 2u] = (uint8_t)(value >> 16u);
    bytes[offset + 3u] = (uint8_t)(value >> 24u);
}

static void put64(uint8_t *bytes, size_t offset, uint64_t value) {
    put32(bytes, offset, (uint32_t)value);
    put32(bytes, offset + 4u, (uint32_t)(value >> 32u));
}

static void build_fixture(
    uint8_t bytes[FILE_SIZE],
    int is_bind,
    uint16_t pointer_format,
    uint64_t pointer_word) {
    size_t payload = PAYLOAD_OFFSET;
    memset(bytes, 0, FILE_SIZE);

    /* Header: version, starts, imports, symbols, count, formats. */
    put32(bytes, payload, 0u);
    put32(bytes, payload + 4u, 28u);
    put32(bytes, payload + 8u, 68u);
    put32(bytes, payload + 12u, 72u);
    put32(bytes, payload + 16u, is_bind ? 1u : 0u);
    put32(bytes, payload + 20u, 1u);
    put32(bytes, payload + 24u, 0u);

    /* starts_in_image: 3 segments; the DATA segment owns one page chain. */
    put32(bytes, payload + 28u, 3u);
    put32(bytes, payload + 32u, 0u);
    put32(bytes, payload + 36u, 16u);
    put32(bytes, payload + 40u, 0u);

    /* starts_in_segment, located 16 bytes after starts_in_image. */
    put32(bytes, payload + 44u, 24u);
    put16(bytes, payload + 48u, 4096u);
    put16(bytes, payload + 50u, pointer_format);
    put64(bytes, payload + 52u, UINT64_C(0x1000));
    put32(bytes, payload + 60u, 0u);
    put16(bytes, payload + 64u, 1u);
    put16(bytes, payload + 66u, 0x20u);

    if (is_bind) {
        put32(bytes, payload + 68u, 1u); /* ordinal 1, name offset 0 */
        bytes[payload + 72u] = (uint8_t)'f';
        bytes[payload + 73u] = (uint8_t)'o';
        bytes[payload + 74u] = (uint8_t)'o';
        bytes[payload + 75u] = 0u;
    }

    put64(bytes, 0x2020u, pointer_word);
}

static const xb_chained_segment_layout segments[3] = {
    { PREFERRED_BASE, UINT64_C(0x1000), UINT64_C(0x1000), UINT64_C(0x1000) },
    { PREFERRED_BASE + UINT64_C(0x1000), UINT64_C(0x1000),
      UINT64_C(0x2000), UINT64_C(0x1000) },
    { PREFERRED_BASE + UINT64_C(0x2000), UINT64_C(0x1000),
      UINT64_C(0x3000), UINT64_C(0x1000) }
};

static int test_rebase(void) {
    uint8_t bytes[FILE_SIZE];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;
    build_fixture(bytes, 0, 6u, UINT64_C(0x20));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    return status == XB_CHAINED_FIXUPS_OK &&
           summary.segment_count == 3u && summary.import_count == 0u &&
           summary.pointer_count == 1u && summary.bind_count == 0u &&
           summary.rebase_count == 1u;
}

static int test_bind(void) {
    uint8_t bytes[FILE_SIZE];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;
    build_fixture(bytes, 1, 6u,
        (UINT64_C(1) << 63u) | (UINT64_C(3) << 24u));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    return status == XB_CHAINED_FIXUPS_OK &&
           summary.import_count == 1u && summary.pointer_count == 1u &&
           summary.bind_count == 1u && summary.rebase_count == 0u;
}

static int test_collect_intents(void) {
    uint8_t bytes[FILE_SIZE];
    xb_chained_fixup_intent intents[2];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;
    size_t count = 0u;

    build_fixture(bytes, 0, 6u, UINT64_C(0x20));
    status = xb_macho_collect_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, intents, 2u, &count, &summary);
    if (status != XB_CHAINED_FIXUPS_OK || count != 1u ||
        intents[0].kind != (uint8_t)XB_CHAINED_FIXUP_REBASE ||
        intents[0].segment_index != 1u ||
        intents[0].segment_offset != UINT64_C(0x20) ||
        intents[0].target_offset != UINT64_C(0x20))
        return 0;

    build_fixture(bytes, 1, 6u,
        (UINT64_C(1) << 63u) | (UINT64_C(3) << 24u));
    status = xb_macho_collect_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, intents, 2u, &count, &summary);
    return status == XB_CHAINED_FIXUPS_OK && count == 1u &&
           intents[0].kind == (uint8_t)XB_CHAINED_FIXUP_BIND &&
           intents[0].segment_index == 1u &&
           intents[0].segment_offset == UINT64_C(0x20) &&
           intents[0].import_index == 0u &&
           intents[0].library_ordinal == 1 &&
           intents[0].symbol_name_length == 3u &&
           intents[0].symbol_name_file_offset == PAYLOAD_OFFSET + 72u &&
           intents[0].import_addend == 0 &&
           intents[0].pointer_addend == 3;
}

static int test_import_addend_formats(void) {
    uint8_t bytes[FILE_SIZE];
    xb_chained_fixup_intent intents[2];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;
    size_t count = 0u;
    const size_t payload = PAYLOAD_OFFSET;

    /* DYLD_CHAINED_IMPORT_ADDEND: signed 32-bit import addend -5. */
    build_fixture(bytes, 1, 6u, UINT64_C(1) << 63u);
    memmove(bytes + payload + 76u, bytes + payload + 72u, 4u);
    put32(bytes, payload + 20u, 2u);
    put32(bytes, payload + 12u, 76u);
    put32(bytes, payload + 72u, UINT32_C(0xFFFFFFFB));
    status = xb_macho_collect_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE + 4u,
        segments, 3u, PREFERRED_BASE, 1u, intents, 2u, &count, &summary);
    if (status != XB_CHAINED_FIXUPS_OK || count != 1u ||
        intents[0].library_ordinal != 1 ||
        intents[0].symbol_name_file_offset != PAYLOAD_OFFSET + 76u ||
        intents[0].symbol_name_length != 3u ||
        intents[0].import_addend != -5 ||
        intents[0].pointer_addend != 0)
        return 0;

    /* DYLD_CHAINED_IMPORT_ADDEND64: signed 64-bit import addend -7. */
    build_fixture(bytes, 1, 6u, UINT64_C(1) << 63u);
    memmove(bytes + payload + 84u, bytes + payload + 72u, 4u);
    put32(bytes, payload + 20u, 3u);
    put32(bytes, payload + 12u, 84u);
    put32(bytes, payload + 68u, 1u);
    put32(bytes, payload + 72u, 0u);
    put64(bytes, payload + 76u, UINT64_C(0xFFFFFFFFFFFFFFF9));
    status = xb_macho_collect_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE + 12u,
        segments, 3u, PREFERRED_BASE, 1u, intents, 2u, &count, &summary);
    if (status != XB_CHAINED_FIXUPS_OK || count != 1u ||
        intents[0].library_ordinal != 1 ||
        intents[0].symbol_name_file_offset != PAYLOAD_OFFSET + 84u ||
        intents[0].symbol_name_length != 3u ||
        intents[0].import_addend != -7 ||
        intents[0].pointer_addend != 0)
        return 0;

    /* Library ordinal zero is a self-image reference. */
    build_fixture(bytes, 1, 6u, UINT64_C(1) << 63u);
    put32(bytes, payload + 68u, 0u);
    status = xb_macho_collect_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, intents, 2u, &count, &summary);
    return status == XB_CHAINED_FIXUPS_OK && count == 1u &&
           intents[0].library_ordinal == 0 &&
           intents[0].import_addend == 0 &&
           intents[0].symbol_name_length == 3u;
}

static int test_two_word_chain(void) {
    uint8_t bytes[FILE_SIZE];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;
    const uint64_t first = (UINT64_C(2) << 51u) | UINT64_C(0x20);
    build_fixture(bytes, 0, 6u, first);
    put64(bytes, 0x2028u, UINT64_C(0x20));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    return status == XB_CHAINED_FIXUPS_OK &&
           summary.pointer_count == 2u && summary.rebase_count == 2u;
}

static int test_rejections(void) {
    uint8_t bytes[FILE_SIZE];
    xb_chained_fixups_summary summary;
    xb_chained_fixups_status status;

    build_fixture(bytes, 0, 2u, UINT64_C(0x20));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    if (status != XB_CHAINED_FIXUPS_UNSUPPORTED) return 0;

    build_fixture(bytes, 0, 6u, UINT64_C(0x5000));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    if (status != XB_CHAINED_FIXUPS_MALFORMED) return 0;

    build_fixture(bytes, 0, 6u, (UINT64_C(1) << 36u) | UINT64_C(0x20));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    if (status != XB_CHAINED_FIXUPS_UNSUPPORTED) return 0;

    build_fixture(bytes, 1, 6u,
        (UINT64_C(1) << 63u) | UINT64_C(1));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    if (status != XB_CHAINED_FIXUPS_MALFORMED) return 0;

    build_fixture(bytes, 0, 6u, (UINT64_C(1) << 63u));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE - 9u,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    if (status != XB_CHAINED_FIXUPS_MALFORMED) return 0;

    build_fixture(bytes, 0, 6u, UINT64_C(0x20));
    put16(bytes, PAYLOAD_OFFSET + 66u, UINT16_C(0x8000));
    status = xb_macho_validate_chained_fixups(
        bytes, sizeof(bytes), PAYLOAD_OFFSET, PAYLOAD_SIZE,
        segments, 3u, PREFERRED_BASE, 1u, &summary);
    return status == XB_CHAINED_FIXUPS_UNSUPPORTED;
}

int main(void) {
    if (!test_rebase()) return 1;
    if (!test_bind()) return 2;
    if (!test_rejections()) return 3;
    if (!test_import_addend_formats()) return 4;
    if (!test_two_word_chain()) return 5;
    if (!test_collect_intents()) return 6;
    puts("XB9_69_CHAINED_IMPORT_METADATA_OK");
    return 0;
}
