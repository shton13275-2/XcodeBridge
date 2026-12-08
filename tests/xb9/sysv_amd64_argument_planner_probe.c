#include "sysv_amd64_argument_planner.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static const xb9_sysv_amd64_type t_f64 = {
    XB9_SYSV_AMD64_TYPE_FLOAT64, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_ptr = {
    XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_vec128 = {
    XB9_SYSV_AMD64_TYPE_VECTOR128, 16u, 16u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_vec256 = {
    XB9_SYSV_AMD64_TYPE_VECTOR256, 32u, 32u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_field mixed_fields[] = {
    {0u, &t_f64}, {8u, &t_ptr}
};
static const xb9_sysv_amd64_type t_mixed = {
    XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u,
    mixed_fields, 2u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_field integer_fields[] = {
    {0u, &t_ptr}, {8u, &t_ptr}
};
static const xb9_sysv_amd64_type t_two_pointers = {
    XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u,
    integer_fields, 2u, NULL, 0u, 0u
};

static int classify(const xb9_sysv_amd64_type *type, uint32_t features,
                    xb9_sysv_amd64_classification *out) {
    return xb9_sysv_amd64_classify_type(type, features, out) ==
           XB9_SYSV_AMD64_CLASSIFIER_OK;
}

static int test_mixed_and_sequential_registers(void) {
    xb9_sysv_amd64_classification mixed;
    xb9_sysv_amd64_argument_state state = {0u, 0u};
    xb9_sysv_amd64_argument_plan first, second;

    CHECK(classify(&t_mixed, 0u, &mixed));
    CHECK(xb9_sysv_amd64_plan_argument(&mixed, &state, &first) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(first.is_stack == 0u);
    CHECK(first.locations[0].bank == XB9_SYSV_AMD64_ARGUMENT_BANK_SSE);
    CHECK(first.locations[0].register_index == 0u);
    CHECK(first.locations[1].bank == XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER);
    CHECK(first.locations[1].register_index == 0u);
    CHECK(state.integer_registers_used == 1u && state.sse_registers_used == 1u);

    CHECK(xb9_sysv_amd64_plan_argument(&mixed, &state, &second) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(second.locations[0].register_index == 1u);
    CHECK(second.locations[1].register_index == 1u);
    CHECK(state.integer_registers_used == 2u && state.sse_registers_used == 2u);
    return 0;
}

static int test_atomic_spill_and_register_rollback(void) {
    xb9_sysv_amd64_classification mixed;
    xb9_sysv_amd64_argument_state state;
    xb9_sysv_amd64_argument_plan plan;

    CHECK(classify(&t_mixed, 0u, &mixed));
    state.integer_registers_used = 5u;
    state.sse_registers_used = 8u;
    CHECK(xb9_sysv_amd64_plan_argument(&mixed, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(plan.is_stack == 1u && plan.stack_size == 16u);
    CHECK(plan.stack_alignment == 8u);
    CHECK(state.integer_registers_used == 5u && state.sse_registers_used == 8u);

    state.integer_registers_used = 6u;
    state.sse_registers_used = 0u;
    CHECK(xb9_sysv_amd64_plan_argument(&mixed, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(plan.is_stack == 1u);
    CHECK(state.integer_registers_used == 6u && state.sse_registers_used == 0u);

    state.integer_registers_used = 5u;
    state.sse_registers_used = 7u;
    CHECK(xb9_sysv_amd64_plan_argument(&mixed, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(plan.is_stack == 0u);
    CHECK(plan.locations[0].register_index == 7u);
    CHECK(plan.locations[1].register_index == 5u);
    CHECK(state.integer_registers_used == 6u && state.sse_registers_used == 8u);
    return 0;
}

static int test_vector_register_lanes(void) {
    xb9_sysv_amd64_classification vector128, vector256;
    xb9_sysv_amd64_argument_state state = {0u, 0u};
    xb9_sysv_amd64_argument_plan plan;

    CHECK(classify(&t_vec128, 0u, &vector128));
    CHECK(xb9_sysv_amd64_plan_argument(&vector128, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(plan.is_stack == 0u && state.sse_registers_used == 1u);
    CHECK(plan.locations[0].register_index == 0u &&
          plan.locations[1].register_index == 0u);
    CHECK(plan.locations[0].register_lane == 0u &&
          plan.locations[1].register_lane == 1u);
    CHECK(plan.locations[0].register_width_bytes == 16u &&
          plan.locations[1].register_width_bytes == 16u);

    state.integer_registers_used = 0u;
    state.sse_registers_used = 0u;
    CHECK(classify(&t_vec256, XB9_SYSV_AMD64_FEATURE_AVX, &vector256));
    CHECK(xb9_sysv_amd64_plan_argument(&vector256, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(plan.is_stack == 0u && state.sse_registers_used == 1u);
    CHECK(plan.locations[0].register_index == 0u &&
          plan.locations[3].register_index == 0u);
    CHECK(plan.locations[0].register_lane == 0u &&
          plan.locations[3].register_lane == 3u);
    CHECK(plan.locations[0].register_width_bytes == 32u &&
          plan.locations[3].register_width_bytes == 32u);
    return 0;
}

static int test_integer_exhaustion_and_stack_alignment(void) {
    xb9_sysv_amd64_classification integers;
    xb9_sysv_amd64_argument_state state = {5u, 0u};
    xb9_sysv_amd64_argument_plan plan;

    CHECK(classify(&t_two_pointers, 0u, &integers));
    CHECK(xb9_sysv_amd64_plan_argument(&integers, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
    CHECK(plan.is_stack == 1u && plan.stack_size == 16u);
    CHECK(state.integer_registers_used == 5u && state.sse_registers_used == 0u);

    {
        xb9_sysv_amd64_classification aligned = {
            32u, 32u, 4u, 1u,
            {XB9_SYSV_AMD64_CLASS_MEMORY, XB9_SYSV_AMD64_CLASS_MEMORY,
             XB9_SYSV_AMD64_CLASS_MEMORY, XB9_SYSV_AMD64_CLASS_MEMORY}
        };
        CHECK(xb9_sysv_amd64_plan_argument(&aligned, &state, &plan) ==
              XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK);
        CHECK(plan.is_stack == 1u && plan.stack_size == 32u);
        CHECK(plan.stack_alignment == 32u);
        CHECK(state.integer_registers_used == 5u &&
              state.sse_registers_used == 0u);
    }
    return 0;
}

static int test_invalid_inputs_are_transactional(void) {
    xb9_sysv_amd64_classification mixed;
    xb9_sysv_amd64_argument_state state = {1u, 2u};
    xb9_sysv_amd64_argument_state before_state = state;
    xb9_sysv_amd64_argument_plan plan, before_plan;
    xb9_sysv_amd64_classification malformed;

    CHECK(classify(&t_mixed, 0u, &mixed));
    memset(&plan, 0xA5, sizeof(plan));
    before_plan = plan;
    CHECK(xb9_sysv_amd64_plan_argument(NULL, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_ARGUMENT);
    CHECK(memcmp(&state, &before_state, sizeof(state)) == 0);
    CHECK(memcmp(&plan, &before_plan, sizeof(plan)) == 0);

    malformed = mixed;
    malformed.eightbytes[0] = XB9_SYSV_AMD64_CLASS_INTEGER;
    malformed.eightbytes[1] = XB9_SYSV_AMD64_CLASS_SSEUP;
    CHECK(xb9_sysv_amd64_plan_argument(&malformed, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION);
    CHECK(memcmp(&state, &before_state, sizeof(state)) == 0);
    CHECK(memcmp(&plan, &before_plan, sizeof(plan)) == 0);

    state.integer_registers_used = 7u;
    CHECK(xb9_sysv_amd64_plan_argument(&mixed, &state, &plan) ==
          XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_ARGUMENT);
    CHECK(memcmp(&plan, &before_plan, sizeof(plan)) == 0);
    return 0;
}

int main(void) {
    int status;
    status = test_mixed_and_sequential_registers();
    if (status != 0) return status;
    status = test_atomic_spill_and_register_rollback();
    if (status != 0) return status;
    status = test_vector_register_lanes();
    if (status != 0) return status;
    status = test_integer_exhaustion_and_stack_alignment();
    if (status != 0) return status;
    status = test_invalid_inputs_are_transactional();
    if (status != 0) return status;

    puts("XB9_99_SYSV_ARGUMENT_REGISTER_PLANNER_OK");
    puts("XB9_99_MIXED_INTEGER_SSE_BANK_ASSIGNMENT_OK");
    puts("XB9_99_SSEUP_VECTOR_LANES_SHARE_ONE_REGISTER_OK");
    puts("XB9_99_AGGREGATE_SPILL_ROLLS_BACK_ALL_REGISTER_CLAIMS_OK");
    puts("XB9_99_INVALID_PLAN_INPUTS_ARE_TRANSACTIONAL_OK");
    return 0;
}
