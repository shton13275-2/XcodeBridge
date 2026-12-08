#include "sysv_amd64_stack_area.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static const xb9_sysv_amd64_type t_pointer = {
    XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_vec256 = {
    XB9_SYSV_AMD64_TYPE_VECTOR256, 32u, 32u, NULL, 0u, NULL, 0u, 0u
};

static int make_plan(const xb9_sysv_amd64_type *type,
                     uint32_t features,
                     xb9_sysv_amd64_argument_state state,
                     xb9_sysv_amd64_argument_plan *out) {
    xb9_sysv_amd64_classification classification;
    if (xb9_sysv_amd64_classify_type(type, features, &classification) !=
        XB9_SYSV_AMD64_CLASSIFIER_OK)
        return 0;
    return xb9_sysv_amd64_plan_argument(&classification, &state, out) ==
           XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK;
}

static int test_single_stack_argument_and_call_alignment(void) {
    xb9_sysv_amd64_argument_plan argument;
    xb9_sysv_amd64_stack_argument_placement placement = {0u, 0u, 0u, 0u};
    xb9_sysv_amd64_stack_area area;
    size_t count = 99u;

    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){6u, 0u},
                    &argument));
    CHECK(argument.is_stack == 1u);
    CHECK(xb9_sysv_amd64_layout_stack_arguments(
              &argument, 1u, &placement, 1u, &count, &area) ==
          XB9_SYSV_AMD64_STACK_AREA_OK);
    CHECK(count == 1u && area.stack_argument_count == 1u);
    CHECK(placement.argument_index == 0u && placement.stack_offset == 0u);
    CHECK(placement.stack_size == 8u && placement.stack_alignment == 8u);
    CHECK(area.alignment == 16u && area.size == 16u);
    return 0;
}

static int test_interleaved_register_and_stack_arguments(void) {
    xb9_sysv_amd64_argument_plan arguments[5];
    xb9_sysv_amd64_stack_argument_placement placements[3];
    xb9_sysv_amd64_stack_area area;
    size_t count = 0u;

    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){0u, 0u},
                    &arguments[0]));
    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){6u, 0u},
                    &arguments[1]));
    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){0u, 0u},
                    &arguments[2]));
    CHECK(make_plan(&t_vec256, XB9_SYSV_AMD64_FEATURE_AVX,
                    (xb9_sysv_amd64_argument_state){0u, 8u}, &arguments[3]));
    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){6u, 0u},
                    &arguments[4]));

    CHECK(arguments[0].is_stack == 0u && arguments[2].is_stack == 0u);
    CHECK(arguments[1].is_stack == 1u && arguments[3].is_stack == 1u &&
          arguments[4].is_stack == 1u);
    CHECK(arguments[3].stack_alignment == 32u);

    CHECK(xb9_sysv_amd64_layout_stack_arguments(
              arguments, 5u, placements, 3u, &count, &area) ==
          XB9_SYSV_AMD64_STACK_AREA_OK);
    CHECK(count == 3u && area.stack_argument_count == 3u);
    CHECK(placements[0].argument_index == 1u &&
          placements[0].stack_offset == 0u);
    CHECK(placements[1].argument_index == 3u &&
          placements[1].stack_offset == 32u);
    CHECK(placements[2].argument_index == 4u &&
          placements[2].stack_offset == 64u);
    CHECK(area.alignment == 32u && area.size == 96u);
    return 0;
}

static int test_empty_and_capacity_behavior(void) {
    xb9_sysv_amd64_argument_plan register_plan;
    xb9_sysv_amd64_stack_argument_placement placement = {7u, 8u, 9u, 10u};
    xb9_sysv_amd64_stack_area area = {77u, 88u, 99u};
    size_t count = 66u;

    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){0u, 0u},
                    &register_plan));
    CHECK(xb9_sysv_amd64_layout_stack_arguments(
              NULL, 0u, NULL, 0u, &count, &area) ==
          XB9_SYSV_AMD64_STACK_AREA_OK);
    CHECK(count == 0u && area.size == 0u && area.alignment == 16u &&
          area.stack_argument_count == 0u);

    count = 66u;
    area.size = 77u;
    area.alignment = 88u;
    area.stack_argument_count = 99u;
    CHECK(make_plan(&t_pointer, 0u, (xb9_sysv_amd64_argument_state){6u, 0u},
                    &register_plan));
    CHECK(xb9_sysv_amd64_layout_stack_arguments(
              &register_plan, 1u, &placement, 0u, &count, &area) ==
          XB9_SYSV_AMD64_STACK_AREA_BUFFER_TOO_SMALL);
    CHECK(count == 66u && area.size == 77u && area.alignment == 88u &&
          area.stack_argument_count == 99u);
    CHECK(placement.argument_index == 7u && placement.stack_offset == 8u);
    return 0;
}

static int test_invalid_plans_and_overflow_are_transactional(void) {
    xb9_sysv_amd64_argument_plan invalid;
    xb9_sysv_amd64_stack_argument_placement placement = {0x55u, 0x66u, 0x77u, 0x88u};
    xb9_sysv_amd64_stack_argument_placement before_placement = placement;
    xb9_sysv_amd64_stack_area area = {0x11u, 0x22u, 0x33u};
    xb9_sysv_amd64_stack_area before_area = area;
    size_t count = 0x44u;

    memset(&invalid, 0, sizeof(invalid));
    invalid.is_stack = 1u;
    invalid.eightbyte_count = 1u;
    invalid.stack_size = 8u;
    invalid.stack_alignment = 8u;
    invalid.locations[0].eightbyte_class = XB9_SYSV_AMD64_CLASS_INTEGER;
    invalid.locations[0].kind = XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER;
    invalid.locations[0].bank = XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER;

    CHECK(xb9_sysv_amd64_layout_stack_arguments(
              &invalid, 1u, &placement, 1u, &count, &area) ==
          XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT_PLAN);
    CHECK(count == 0x44u && memcmp(&area, &before_area, sizeof(area)) == 0);
    CHECK(memcmp(&placement, &before_placement, sizeof(placement)) == 0);

    invalid.locations[0].kind = XB9_SYSV_AMD64_ARGUMENT_LOCATION_STACK;
    invalid.locations[0].bank = XB9_SYSV_AMD64_ARGUMENT_BANK_NONE;
    invalid.stack_size = SIZE_MAX - 7u;
    CHECK(xb9_sysv_amd64_layout_stack_arguments(
              &invalid, 1u, &placement, 1u, &count, &area) ==
          XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW);
    CHECK(count == 0x44u && memcmp(&area, &before_area, sizeof(area)) == 0);
    CHECK(memcmp(&placement, &before_placement, sizeof(placement)) == 0);
    return 0;
}

int main(void) {
    int status;
    status = test_single_stack_argument_and_call_alignment();
    if (status != 0) return status;
    status = test_interleaved_register_and_stack_arguments();
    if (status != 0) return status;
    status = test_empty_and_capacity_behavior();
    if (status != 0) return status;
    status = test_invalid_plans_and_overflow_are_transactional();
    if (status != 0) return status;

    puts("XB9_100_SYSV_STACK_ARGUMENT_AREA_LAYOUT_OK");
    puts("XB9_100_REGISTER_AND_STACK_ARGUMENTS_PRESERVE_DECLARATION_ORDER_OK");
    puts("XB9_100_32_BYTE_VECTOR_STACK_ALIGNMENT_AND_PADDING_OK");
    puts("XB9_100_EMPTY_AND_CAPACITY_BOUNDARIES_OK");
    puts("XB9_100_OVERFLOW_AND_INVALID_PLAN_REJECTION_TRANSACTIONAL_OK");
    return 0;
}
