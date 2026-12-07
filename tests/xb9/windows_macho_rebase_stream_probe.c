#include "macho_rebase_stream.h"

#include <stdio.h>
#include <string.h>

static int check(
    const char *label, const uint8_t *stream, size_t stream_size,
    const xb_rebase_segment_layout *segments, size_t segment_count,
    xb_rebase_status expected, const uint64_t *expected_offsets,
    size_t expected_count) {
    xb_rebase_intent intents[XB_REBASE_MAX_INTENTS];
    size_t count = 99u, i;
    xb_rebase_status status;
    memset(intents, 0, sizeof(intents));
    status = xb_macho_parse_classic_rebase_stream(
        stream, stream_size, segments, segment_count,
        intents, XB_REBASE_MAX_INTENTS, &count);
    if (status != expected || count != expected_count) {
        fprintf(stderr, "%s: %s count=%zu expected=%s count=%zu\n",
            label, xb_rebase_status_name(status), count,
            xb_rebase_status_name(expected), expected_count);
        return 0;
    }
    if (status == XB_REBASE_OK) {
        for (i = 0u; i < count; ++i) {
            if (intents[i].segment_index != 0u ||
                intents[i].segment_offset != expected_offsets[i])
                return 0;
        }
    }
    return 1;
}

int main(void) {
    static const xb_rebase_segment_layout segments[] = {
        { UINT64_C(0x1000), UINT64_C(0x1000) }
    };
    static const uint64_t expected[] = { 0u, 24u, 32u, 40u };
    static const uint8_t valid[] = {
        0x11u, 0x20u, 0x00u, 0x51u,
        0x30u, 0x08u, 0x41u,
        0x70u, 0x00u,
        0x82u, 0x02u, 0x00u, 0x00u
    };
    static const uint8_t truncated_uleb[] = { 0x11u, 0x20u, 0x80u };
    static const uint8_t bad_segment[] = {
        0x11u, 0x21u, 0x00u, 0x51u, 0x00u
    };
    static const uint8_t bad_type[] = { 0x12u, 0x20u, 0x00u, 0x51u, 0x00u };
    static const uint8_t bad_destination[] = {
        0x11u, 0x20u, 0x80u, 0x20u, 0x51u, 0x00u
    };
    static const uint8_t duplicate[] = {
        0x11u, 0x20u, 0x00u, 0x51u,
        0x20u, 0x00u, 0x51u, 0x00u
    };
    int ok = 1;
    ok &= check("valid", valid, sizeof(valid), segments, 1u,
                XB_REBASE_OK, expected, 4u);
    ok &= check("truncated-uleb", truncated_uleb,
                sizeof(truncated_uleb), segments, 1u,
                XB_REBASE_MALFORMED, NULL, 0u);
    ok &= check("bad-segment", bad_segment, sizeof(bad_segment),
                segments, 1u, XB_REBASE_MALFORMED, NULL, 0u);
    ok &= check("bad-type", bad_type, sizeof(bad_type), segments, 1u,
                XB_REBASE_UNSUPPORTED, NULL, 0u);
    ok &= check("bad-destination", bad_destination,
                sizeof(bad_destination), segments, 1u,
                XB_REBASE_MALFORMED, NULL, 0u);
    ok &= check("duplicate", duplicate, sizeof(duplicate),
                segments, 1u, XB_REBASE_MALFORMED, NULL, 0u);
    if (!ok) return 1;
    puts("XB9_66_CLASSIC_REBASE_STREAM_OK");
    return 0;
}
