#include "sysv_amd64_win64_call_frame.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static const xb9_sysv_amd64_type t_pointer = {
    XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_f32 = {
    XB9_SYSV_AMD64_TYPE_FLOAT32, 4u, 4u, NULL, 0u, NULL, 0u, 0u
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

static int classify(const xb9_sysv_amd64_type *type, uint32_t features,
                    xb9_sysv_amd64_classification *out) {
    return xb9_sysv_amd64_classify_type(type, features, out) ==
           XB9_SYSV_AMD64_CLASSIFIER_OK;
}

static int plan_signature(
    const xb9_sysv_amd64_type *const *types,
    size_t count,
    xb9_sysv_amd64_classification *classifications,
    xb9_sysv_amd64_argument_plan *plans,
    xb9_sysv_amd64_signature_plan *signature) {
    size_t index, stack_count = 0u;
    xb9_sysv_amd64_stack_argument_placement placements[XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS];
    for (index = 0u; index < count; ++index) {
        uint32_t features = types[index] == &t_vec256
            ? XB9_SYSV_AMD64_FEATURE_AVX : 0u;
        if (!classify(types[index], features, &classifications[index]))
            return 0;
    }
    return xb9_sysv_amd64_plan_signature(
        classifications, count, NULL, plans, count, placements,
        XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS, &stack_count, signature) ==
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK;
}

static int test_positional_register_materialization(void) {
    const xb9_sysv_amd64_type *types[] = {
        &t_pointer, &t_f64, &t_mixed, &t_f32
    };
    xb9_sysv_amd64_classification classifications[4];
    xb9_sysv_amd64_argument_plan plans[4];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_argument_value values[4];
    xb9_sysv_amd64_win64_call_frame frame;
    uintptr_t integer_value = (uintptr_t)0x1122334455667788ULL;
    double double_value = 17.25;
    struct { double floating; uintptr_t integer; } mixed_value = {
        -9.5, (uintptr_t)0xAABBCCDDEEFF0011ULL
    };
    float float_value = 3.5f;
    uintptr_t mixed_pointer = 0u;

    CHECK(plan_signature(types, 4u, classifications, plans, &signature));
    values[0] = (xb9_sysv_amd64_win64_argument_value){
        &integer_value, sizeof(integer_value), 8u,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    values[1] = (xb9_sysv_amd64_win64_argument_value){
        &double_value, sizeof(double_value), 8u,
        XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };
    values[2] = (xb9_sysv_amd64_win64_argument_value){
        &mixed_value, sizeof(mixed_value), 8u,
        XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE
    };
    values[3] = (xb9_sysv_amd64_win64_argument_value){
        &float_value, sizeof(float_value), 4u,
        XB9_SYSV_AMD64_WIN64_VALUE_FLOAT32
    };

    CHECK(xb9_sysv_amd64_build_win64_call_frame(
        plans, classifications, &signature, values, 4u, &frame) ==
        XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK);
    CHECK(frame.argument_count == 4u && frame.stack_argument_bytes == 0u);
    CHECK(frame.integer_registers[0] == integer_value);
    CHECK(memcmp(frame.sse_registers[1], &double_value,
                 sizeof(double_value)) == 0);
    CHECK(frame.argument_transport[0] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER);
    CHECK(frame.argument_transport[1] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_SSE_REGISTER);
    CHECK(frame.argument_transport[2] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT);
    CHECK(frame.argument_transport[3] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_SSE_REGISTER);
    CHECK(frame.source_argument_was_stack[2] == 0u);

    mixed_pointer = frame.integer_registers[2];
    CHECK(mixed_pointer == (uintptr_t)(void *)frame.indirect_storage);
    CHECK(memcmp((const void *)mixed_pointer, &mixed_value,
                 sizeof(mixed_value)) == 0);
    CHECK(frame.indirect_storage_bytes == sizeof(mixed_value));
    CHECK(frame.integer_registers[1] == 0u);
    CHECK(frame.integer_registers[3] == 0u);
    CHECK(frame.sse_registers[0][0] == 0u);
    CHECK(frame.sse_registers[2][0] == 0u);
    return 0;
}

static int test_stack_and_aligned_indirect_materialization(void) {
    const xb9_sysv_amd64_type *types[9];
    xb9_sysv_amd64_classification classifications[9];
    xb9_sysv_amd64_argument_plan plans[9];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_argument_value values[9];
    xb9_sysv_amd64_win64_call_frame frame;
    uintptr_t integer_values[6] = {
        11u, 22u, 33u, 44u, 55u, 66u
    };
    struct { double floating; uintptr_t integer; } mixed_value = {
        4.75, (uintptr_t)0x76543210U
    };
    _Alignas(32) unsigned char vector_value[32];
    double tail_float = 8.125;
    uintptr_t stack_mixed_pointer = 0u, stack_vector_pointer = 0u;
    size_t index;

    for (index = 0u; index < 6u; ++index) types[index] = &t_pointer;
    types[6] = &t_mixed;
    types[7] = &t_vec256;
    types[8] = &t_f64;
    memset(vector_value, 0x6D, sizeof(vector_value));
    CHECK(plan_signature(types, 9u, classifications, plans, &signature));
    CHECK(plans[6].is_stack == 1u);
    CHECK(plans[7].is_stack == 0u);
    CHECK(plans[8].is_stack == 0u);
    CHECK(signature.stack_area.stack_argument_count == 1u);

    for (index = 0u; index < 6u; ++index) {
        values[index] = (xb9_sysv_amd64_win64_argument_value){
            &integer_values[index], sizeof(integer_values[index]), 8u,
            XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
        };
    }
    values[6] = (xb9_sysv_amd64_win64_argument_value){
        &mixed_value, sizeof(mixed_value), 8u,
        XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE
    };
    values[7] = (xb9_sysv_amd64_win64_argument_value){
        vector_value, sizeof(vector_value), 32u,
        XB9_SYSV_AMD64_WIN64_VALUE_VECTOR
    };
    values[8] = (xb9_sysv_amd64_win64_argument_value){
        &tail_float, sizeof(tail_float), 8u,
        XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };

    CHECK(xb9_sysv_amd64_build_win64_call_frame(
        plans, classifications, &signature, values, 9u, &frame) ==
        XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK);
    CHECK(frame.stack_argument_bytes == 40u);
    CHECK(frame.indirect_storage_bytes == 64u);
    CHECK(frame.source_argument_was_stack[6] == 1u);
    CHECK(frame.argument_transport[6] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_INDIRECT);
    CHECK(frame.argument_transport[7] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_INDIRECT);
    CHECK(frame.argument_transport[8] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_VALUE);
    CHECK(memcmp(frame.stack_arguments, &integer_values[4], 8u) == 0);
    CHECK(memcmp(frame.stack_arguments + 8u, &integer_values[5], 8u) == 0);
    memcpy(&stack_mixed_pointer, frame.stack_arguments + 16u,
           sizeof(stack_mixed_pointer));
    memcpy(&stack_vector_pointer, frame.stack_arguments + 24u,
           sizeof(stack_vector_pointer));
    CHECK(stack_mixed_pointer ==
          (uintptr_t)(void *)frame.indirect_storage);
    CHECK(stack_vector_pointer ==
          (uintptr_t)(void *)(frame.indirect_storage + 32u));
    CHECK((stack_vector_pointer % 32u) == 0u);
    CHECK(memcmp((const void *)stack_mixed_pointer, &mixed_value,
                 sizeof(mixed_value)) == 0);
    CHECK(memcmp((const void *)stack_vector_pointer, vector_value,
                 sizeof(vector_value)) == 0);
    CHECK(memcmp(frame.stack_arguments + 32u, &tail_float,
                 sizeof(tail_float)) == 0);
    return 0;
}

static int test_failure_is_transactional(void) {
    const xb9_sysv_amd64_type *types[] = { &t_pointer };
    xb9_sysv_amd64_classification classifications[1];
    xb9_sysv_amd64_argument_plan plans[1];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_argument_value values[1];
    xb9_sysv_amd64_win64_call_frame frame, before;
    uintptr_t value = 0x12345678u;

    CHECK(plan_signature(types, 1u, classifications, plans, &signature));
    values[0] = (xb9_sysv_amd64_win64_argument_value){
        &value, sizeof(value) - 1u, 8u,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    memset(&frame, 0xA7, sizeof(frame));
    before = frame;
    CHECK(xb9_sysv_amd64_build_win64_call_frame(
        plans, classifications, &signature, values, 1u, &frame) ==
        XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE);
    CHECK(memcmp(&frame, &before, sizeof(frame)) == 0);

    values[0].byte_count = sizeof(value);
    values[0].alignment = 64u;
    CHECK(xb9_sysv_amd64_build_win64_call_frame(
        plans, classifications, &signature, values, 1u, &frame) ==
        XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE);
    CHECK(memcmp(&frame, &before, sizeof(frame)) == 0);
    return 0;
}

int main(void) {
    int status;
    status = test_positional_register_materialization(); if (status) return status;
    status = test_stack_and_aligned_indirect_materialization(); if (status) return status;
    status = test_failure_is_transactional(); if (status) return status;
    puts("XB9_102_SYSV_TO_WIN64_CALL_FRAME_MATERIALIZED_OK");
    puts("XB9_102_POSITIONAL_GP_XMM_AND_STACK_ARGUMENTS_OK");
    puts("XB9_102_AGGREGATE_VECTOR_INDIRECT_TEMPORARIES_OK");
    puts("XB9_102_SOURCE_SPILL_PLAN_PRESERVED_AND_OUTPUT_TRANSACTIONAL_OK");
    return 0;
}
