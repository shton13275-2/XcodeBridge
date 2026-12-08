#include "sysv_amd64_signature_planner.h"
#include <stdio.h>
#include <string.h>
#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static const xb9_sysv_amd64_type t_pointer = {
    XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_f64 = {
    XB9_SYSV_AMD64_TYPE_FLOAT64, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_vec256 = {
    XB9_SYSV_AMD64_TYPE_VECTOR256, 32u, 32u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_field mixed_fields[] = {
    {0u, &t_f64}, {8u, &t_pointer}
};
static const xb9_sysv_amd64_type t_mixed = {
    XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u, mixed_fields, 2u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_field pair_fields[] = {
    {0u, &t_pointer}, {8u, &t_pointer}
};
static const xb9_sysv_amd64_type t_pair = {
    XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u, pair_fields, 2u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_large = {
    XB9_SYSV_AMD64_TYPE_STRUCT, 40u, 8u, NULL, 0u, NULL, 0u, 0u
};
static int classify(const xb9_sysv_amd64_type *type, uint32_t features,
                    xb9_sysv_amd64_classification *out) {
    return xb9_sysv_amd64_classify_type(type, features, out) ==
           XB9_SYSV_AMD64_CLASSIFIER_OK;
}

static int test_composed_mixed_register_and_stack_signature(void) {
    xb9_sysv_amd64_classification args[9], result;
    xb9_sysv_amd64_argument_plan plans[9];
    xb9_sysv_amd64_stack_argument_placement placements[3];
    xb9_sysv_amd64_signature_plan signature;
    size_t count = 0u, i;
    for (i = 0u; i < 6u; ++i) CHECK(classify(&t_pointer, 0u, &args[i]));
    CHECK(classify(&t_mixed, 0u, &args[6]));
    CHECK(classify(&t_vec256, XB9_SYSV_AMD64_FEATURE_AVX, &args[7]));
    CHECK(classify(&t_f64, 0u, &args[8]));
    CHECK(classify(&t_f64, 0u, &result));
    CHECK(xb9_sysv_amd64_plan_signature(args, 9u, &result,
              plans, 9u, placements, 3u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK);
    CHECK(plans[0].locations[0].register_index == 0u);
    CHECK(plans[5].locations[0].register_index == 5u);
    CHECK(plans[6].is_stack == 1u && plans[6].stack_size == 16u);
    CHECK(plans[7].is_stack == 0u);
    CHECK(plans[7].locations[0].register_index == 0u);
    CHECK(plans[7].locations[3].register_lane == 3u);
    CHECK(plans[8].locations[0].register_index == 1u);
    CHECK(count == 1u && placements[0].argument_index == 6u);
    CHECK(signature.stack_area.stack_argument_count == 1u);
    CHECK(signature.stack_area.alignment == 16u &&
          signature.stack_area.size == 16u);
    CHECK(signature.argument_registers_used.integer_registers_used == 6u);
    CHECK(signature.argument_registers_used.sse_registers_used == 2u);
    CHECK(signature.result.locations[0].bank == XB9_SYSV_AMD64_RETURN_BANK_SSE);
    CHECK(signature.result.locations[0].register_index == 0u);
    return 0;
}

static int test_hidden_sret_register_shift(void) {
    xb9_sysv_amd64_classification args[2], result;
    xb9_sysv_amd64_argument_plan plans[2];
    xb9_sysv_amd64_signature_plan signature;
    size_t count = 0u;
    CHECK(classify(&t_pointer, 0u, &args[0]));
    CHECK(classify(&t_f64, 0u, &args[1]));
    CHECK(classify(&t_large, 0u, &result) && result.is_memory == 1u);
    CHECK(xb9_sysv_amd64_plan_signature(args, 2u, &result,
              plans, 2u, NULL, 0u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK);
    CHECK(signature.result.has_hidden_result_pointer == 1u);
    CHECK(signature.result.hidden_result_pointer_return_register_is_rax == 1u);
    CHECK(signature.hidden_result_pointer_argument_register_index == 0u);
    CHECK(plans[0].locations[0].bank == XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER);
    CHECK(plans[0].locations[0].register_index == 1u);
    CHECK(plans[1].locations[0].bank == XB9_SYSV_AMD64_ARGUMENT_BANK_SSE);
    CHECK(plans[1].locations[0].register_index == 0u);
    CHECK(signature.argument_registers_used.integer_registers_used == 2u);
    CHECK(signature.argument_registers_used.sse_registers_used == 1u);
    CHECK(count == 0u && signature.stack_area.size == 0u);
    CHECK(signature.result.locations[0].kind ==
          XB9_SYSV_AMD64_RETURN_LOCATION_MEMORY);
    return 0;
}

static int test_integer_sse_vector_and_void_returns(void) {
    xb9_sysv_amd64_classification mixed, pair, vector;
    xb9_sysv_amd64_signature_plan signature;
    size_t count = 0u;
    CHECK(classify(&t_mixed, 0u, &mixed));
    CHECK(xb9_sysv_amd64_plan_signature(NULL, 0u, &mixed,
              NULL, 0u, NULL, 0u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK);
    CHECK(signature.result.locations[0].bank == XB9_SYSV_AMD64_RETURN_BANK_SSE);
    CHECK(signature.result.locations[0].register_index == 0u);
    CHECK(signature.result.locations[1].bank == XB9_SYSV_AMD64_RETURN_BANK_INTEGER);
    CHECK(signature.result.locations[1].register_index == 0u);
    CHECK(classify(&t_pair, 0u, &pair));
    CHECK(xb9_sysv_amd64_plan_signature(NULL, 0u, &pair,
              NULL, 0u, NULL, 0u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK);
    CHECK(signature.result.locations[0].register_index == 0u);
    CHECK(signature.result.locations[1].register_index == 1u);
    CHECK(classify(&t_vec256, XB9_SYSV_AMD64_FEATURE_AVX, &vector));
    CHECK(xb9_sysv_amd64_plan_signature(NULL, 0u, &vector,
              NULL, 0u, NULL, 0u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK);
    CHECK(signature.result.locations[0].register_width_bytes == 32u);
    CHECK(signature.result.locations[3].register_lane == 3u);
    CHECK(xb9_sysv_amd64_plan_signature(NULL, 0u, NULL,
              NULL, 0u, NULL, 0u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK);
    CHECK(signature.result.has_value == 0u);
    CHECK(signature.result.has_hidden_result_pointer == 0u);
    return 0;
}

static int test_outputs_are_transactional(void) {
    xb9_sysv_amd64_classification args[7], invalid_result;
    xb9_sysv_amd64_argument_plan plans[7], before_plans[7];
    xb9_sysv_amd64_stack_argument_placement placements[1], before_placements[1];
    xb9_sysv_amd64_signature_plan signature, before_signature;
    size_t count = 0x77u;
    size_t index;
    for (index = 0u; index < 7u; ++index)
        CHECK(classify(&t_pointer, 0u, &args[index]));
    memset(plans, 0xA5, sizeof(plans)); memcpy(before_plans, plans, sizeof(plans));
    memset(placements, 0x5A, sizeof(placements));
    memcpy(before_placements, placements, sizeof(placements));
    memset(&signature, 0x3C, sizeof(signature)); before_signature = signature;
    CHECK(xb9_sysv_amd64_plan_signature(args, 7u, NULL,
              plans, 7u, NULL, 0u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_BUFFER_TOO_SMALL);
    CHECK(count == 0x77u);
    CHECK(memcmp(plans, before_plans, sizeof(plans)) == 0);
    CHECK(memcmp(&signature, &before_signature, sizeof(signature)) == 0);
    CHECK(classify(&t_f64, 0u, &invalid_result));
    invalid_result.eightbytes[0] = XB9_SYSV_AMD64_CLASS_SSEUP;
    CHECK(xb9_sysv_amd64_plan_signature(args, 7u, &invalid_result,
              plans, 7u, placements, 1u, &count, &signature) ==
          XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION);
    CHECK(count == 0x77u);
    CHECK(memcmp(plans, before_plans, sizeof(plans)) == 0);
    CHECK(memcmp(placements, before_placements, sizeof(placements)) == 0);
    CHECK(memcmp(&signature, &before_signature, sizeof(signature)) == 0);
    return 0;
}

int main(void) {
    int status;
    status = test_composed_mixed_register_and_stack_signature(); if(status) return status;
    status = test_hidden_sret_register_shift(); if(status) return status;
    status = test_integer_sse_vector_and_void_returns(); if(status) return status;
    status = test_outputs_are_transactional(); if(status) return status;
    puts("XB9_101_SYSV_FUNCTION_SIGNATURE_PLAN_OK");
    puts("XB9_101_REGISTER_STACK_AND_MIXED_BANK_LAYOUT_COMPOSED_OK");
    puts("XB9_101_HIDDEN_SRET_RDI_RESERVATION_AND_RAX_ECHO_OK");
    puts("XB9_101_INTEGER_SSE_VECTOR_RETURN_REGISTERS_OK");
    puts("XB9_101_SIGNATURE_OUTPUTS_ARE_TRANSACTIONAL_OK");
    return 0;
}
