#include "macho_bind_apply.h"

#include <stdio.h>
#include <string.h>

static void init_intent(xb_bind_intent *intent, uint64_t offset,
                        int64_t addend) {
    memset(intent, 0, sizeof(*intent));
    memcpy(intent->symbol, "_fixture_symbol", sizeof("_fixture_symbol"));
    intent->dylib_ordinal = 1u;
    intent->segment_index = 0u;
    intent->segment_offset = offset;
    intent->addend = addend;
    intent->bind_type = 1u;
}

static int unchanged(const uint8_t *actual, const uint8_t *before,
                     size_t size) {
    return memcmp(actual, before, size) == 0;
}

static int test_pre_resolved_batch(void) {
    uint8_t image[32], before[32];
    xb_bind_segment segment = { 0u, sizeof(image) };
    xb_bind_resolved_intent intents[2] = {
        { 0u, 0u, -1 },
        { 0u, 8u, 2 }
    };
    uint64_t addresses[2] = {
        UINT64_C(0x1122334455667788),
        UINT64_C(0x0102030405060708)
    };
    xb_bind_apply_status status;

    memset(image, 0xA5, sizeof(image));
    memcpy(before, image, sizeof(image));
    status = xb_macho_validate_resolved_bind_batch(
        sizeof(image), &segment, 1u, intents, addresses, 2u);
    if (status != XB_BIND_APPLY_OK || !unchanged(image, before, sizeof(image)))
        return 0;

    status = xb_macho_apply_resolved_bind_batch(
        image, sizeof(image), &segment, 1u, intents, addresses, 2u);
    if (status != XB_BIND_APPLY_OK ||
        image[0] != 0x87u || image[7] != 0x11u ||
        image[8] != 0x0Au || image[15] != 0x01u)
        return 0;

    memcpy(before, image, sizeof(image));
    intents[1].segment_offset = 4u;
    status = xb_macho_validate_resolved_bind_batch(
        sizeof(image), &segment, 1u, intents, addresses, 2u);
    return status == XB_BIND_APPLY_OVERLAPPING_DESTINATIONS &&
           unchanged(image, before, sizeof(image));
}

int main(void) {
    uint8_t image[32], before[32];
    xb_bind_segment segments[1] = { { 0u, sizeof(image) } };
    xb_bind_intent intents[2];
    uint64_t addresses[2] = { UINT64_C(0x1122334455667788),
                              UINT64_C(0x0102030405060708) };
    xb_bind_apply_status status;

    memset(image, 0xA5, sizeof(image));
    init_intent(&intents[0], 0u, 0);
    status = xb_macho_apply_bind_batch(image, sizeof(image), segments, 1u,
                                       intents, addresses, 1u);
    if (status != XB_BIND_APPLY_OK ||
        image[0] != 0x88u || image[1] != 0x77u ||
        image[6] != 0x22u || image[7] != 0x11u)
        return 1;

    memset(image, 0xA5, sizeof(image));
    memcpy(before, image, sizeof(image));
    init_intent(&intents[0], 0u, 0);
    init_intent(&intents[1], 28u, 0);
    status = xb_macho_apply_bind_batch(image, sizeof(image), segments, 1u,
                                       intents, addresses, 2u);
    if (status != XB_BIND_APPLY_MALFORMED ||
        !unchanged(image, before, sizeof(image)))
        return 2;

    init_intent(&intents[0], 0u, 0);
    init_intent(&intents[1], 4u, 0);
    status = xb_macho_apply_bind_batch(image, sizeof(image), segments, 1u,
                                       intents, addresses, 2u);
    if (status != XB_BIND_APPLY_OVERLAPPING_DESTINATIONS ||
        !unchanged(image, before, sizeof(image)))
        return 3;

    addresses[0] = UINT64_MAX;
    init_intent(&intents[0], 0u, 1);
    status = xb_macho_apply_bind_batch(image, sizeof(image), segments, 1u,
                                       intents, addresses, 1u);
    if (status != XB_BIND_APPLY_ADDRESS_OVERFLOW ||
        !unchanged(image, before, sizeof(image)))
        return 4;

    init_intent(&intents[0], 0u, 0);
    intents[0].bind_type = 2u;
    status = xb_macho_apply_bind_batch(image, sizeof(image), segments, 1u,
                                       intents, addresses, 1u);
    if (status != XB_BIND_APPLY_UNSUPPORTED ||
        !unchanged(image, before, sizeof(image)))
        return 5;

    intents[0].bind_type = 1u;
    segments[0].image_offset = 24u;
    segments[0].size = 16u;
    status = xb_macho_apply_bind_batch(image, sizeof(image), segments, 1u,
                                       intents, addresses, 1u);
    if (status != XB_BIND_APPLY_MALFORMED ||
        !unchanged(image, before, sizeof(image)))
        return 6;

    if (!test_pre_resolved_batch()) return 7;
    puts("XB9_21_TRANSACTIONAL_BIND_APPLY_OK");
    return 0;
}
