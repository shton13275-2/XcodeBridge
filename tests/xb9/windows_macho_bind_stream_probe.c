#include "macho_bind_stream.h"

#include <stdio.h>
#include <string.h>

static int expect_status(const char *name, const uint8_t *stream, size_t size,
                         size_t dependencies, const uint64_t *segments,
                         size_t segment_count, size_t capacity,
                         xb_bind_status expected, size_t expected_count) {
    xb_bind_intent intents[XB_BIND_MAX_INTENTS];
    size_t count = 99u;
    xb_bind_status status;
    memset(intents, 0, sizeof(intents));
    status = xb_macho_parse_classic_bind_stream(
        stream, size, dependencies, segments, segment_count,
        intents, capacity, &count);
    if (status != expected || count != expected_count) {
        fprintf(stderr, "%s: got %s count=%zu expected %s count=%zu\n",
                name, xb_bind_status_name(status), count,
                xb_bind_status_name(expected), expected_count);
        return 0;
    }
    if (status == XB_BIND_OK &&
        (count != 1u || strcmp(intents[0].symbol, "_fixture_symbol") != 0 ||
         intents[0].dylib_ordinal != 1u || intents[0].segment_index != 0u ||
         intents[0].segment_offset != 0u || intents[0].bind_type != 1u ||
         intents[0].addend != 0))
        return 0;
    return 1;
}

int main(void) {
    static const uint64_t segments[] = { 16u };
    static const uint8_t valid[] = {
        0x11u, 0x40u, '_','f','i','x','t','u','r','e','_','s','y','m','b','o','l',0x00u,
        0x51u, 0x70u, 0x00u, 0x90u, 0x00u
    };
    static const uint8_t truncated_uleb[] = {
        0x11u, 0x40u, 'x',0x00u, 0x51u, 0x70u, 0x80u
    };
    static const uint8_t unterminated_symbol[] = {
        0x11u, 0x40u, 'x', 0x51u, 0x00u
    };
    static const uint8_t unsupported_opcode[] = { 0xD0u, 0x00u };
    static const uint8_t bad_ordinal[] = {
        0x12u, 0x40u, 'x',0x00u, 0x51u, 0x70u, 0x00u, 0x90u, 0x00u
    };
    static const uint8_t bad_destination[] = {
        0x11u, 0x40u, 'x',0x00u, 0x51u, 0x70u, 0x09u, 0x90u, 0x00u
    };
    int ok = 1;

    ok &= expect_status("valid", valid, sizeof(valid), 1u, segments, 1u,
                        XB_BIND_MAX_INTENTS, XB_BIND_OK, 1u);
    ok &= expect_status("truncated-uleb", truncated_uleb,
                        sizeof(truncated_uleb), 1u, segments, 1u,
                        XB_BIND_MAX_INTENTS, XB_BIND_MALFORMED, 0u);
    ok &= expect_status("unterminated-symbol", unterminated_symbol,
                        sizeof(unterminated_symbol), 1u, segments, 1u,
                        XB_BIND_MAX_INTENTS, XB_BIND_MALFORMED, 0u);
    ok &= expect_status("unsupported-opcode", unsupported_opcode,
                        sizeof(unsupported_opcode), 1u, segments, 1u,
                        XB_BIND_MAX_INTENTS, XB_BIND_UNSUPPORTED, 0u);
    ok &= expect_status("bad-ordinal", bad_ordinal, sizeof(bad_ordinal),
                        1u, segments, 1u, XB_BIND_MAX_INTENTS,
                        XB_BIND_UNSUPPORTED, 0u);
    ok &= expect_status("bad-destination", bad_destination,
                        sizeof(bad_destination), 1u, segments, 1u,
                        XB_BIND_MAX_INTENTS, XB_BIND_MALFORMED, 0u);
    ok &= expect_status("capacity", valid, sizeof(valid), 1u, segments, 1u,
                        0u, XB_BIND_CAPACITY_EXCEEDED, 0u);
    if (!ok) return 1;
    puts("XB9_19_CLASSIC_BIND_STREAM_OK");
    return 0;
}
