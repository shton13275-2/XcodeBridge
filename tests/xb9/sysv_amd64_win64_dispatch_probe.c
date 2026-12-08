#include "sysv_amd64_win64_invoke.h"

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
static const xb9_sysv_amd64_field mixed_fields[] = {
    {0u, &t_f64}, {8u, &t_pointer}
};
static const xb9_sysv_amd64_type t_mixed = {
    XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u, mixed_fields, 2u, NULL, 0u, 0u
};

typedef struct xb9_test_mixed_value {
    double floating;
    uintptr_t integer;
} xb9_test_mixed_value;

static int build_frame(
    const xb9_sysv_amd64_type *const *types,
    const xb9_sysv_amd64_win64_argument_value *values,
    size_t count,
    xb9_sysv_amd64_classification *classifications,
    xb9_sysv_amd64_argument_plan *plans,
    xb9_sysv_amd64_signature_plan *signature,
    xb9_sysv_amd64_win64_call_frame *frame) {
    xb9_sysv_amd64_stack_argument_placement placements
        [XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS];
    size_t index, stack_count = 0u;

    for (index = 0u; index < count; ++index) {
        if (xb9_sysv_amd64_classify_type(
                types[index], 0u, &classifications[index]) !=
            XB9_SYSV_AMD64_CLASSIFIER_OK)
            return 0;
    }
    if (xb9_sysv_amd64_plan_signature(
            classifications, count, NULL, plans, count, placements,
            XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS, &stack_count, signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK)
        return 0;
    return xb9_sysv_amd64_build_win64_call_frame(
        plans, classifications, signature, values, count, frame) ==
        XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK;
}

#if defined(__clang__) || defined(__GNUC__)
#define XB9_NOINLINE __attribute__((noinline))
#else
#define XB9_NOINLINE
#endif

static XB9_NOINLINE uintptr_t xb9_integer_stack_target(
    uintptr_t first,
    double second,
    const xb9_test_mixed_value *third,
    float fourth,
    uintptr_t fifth,
    uintptr_t sixth,
    double seventh) {
    return first + (uintptr_t)(second * 10.0) +
        (uintptr_t)(third->floating * 100.0) + third->integer +
        (uintptr_t)(fourth * 1000.0) + fifth * 3u + sixth * 5u +
        (uintptr_t)(seventh * 7.0);
}

static XB9_NOINLINE double xb9_floating_return_target(
    double first, uintptr_t second, double third) {
    return first * 2.0 + (double)second + third;
}

static int test_integer_dispatch_and_stack_arguments(void) {
    const xb9_sysv_amd64_type *types[] = {
        &t_pointer, &t_f64, &t_mixed, &t_f32, &t_pointer, &t_pointer, &t_f64
    };
    xb9_sysv_amd64_classification classifications[7];
    xb9_sysv_amd64_argument_plan plans[7];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_argument_value values[7];
    xb9_sysv_amd64_win64_call_frame frame;
    xb9_sysv_amd64_win64_return_snapshot result;
    uintptr_t first = 17u, fifth = 19u, sixth = 23u;
    double second = 2.0, seventh = 6.0;
    xb9_test_mixed_value third = {3.5, (uintptr_t)0x12345678u};
    float fourth = 4.0f;
    uintptr_t expected;

    values[0] = (xb9_sysv_amd64_win64_argument_value){
        &first, sizeof(first), 8u, XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    values[1] = (xb9_sysv_amd64_win64_argument_value){
        &second, sizeof(second), 8u, XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };
    values[2] = (xb9_sysv_amd64_win64_argument_value){
        &third, sizeof(third), 8u, XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE
    };
    values[3] = (xb9_sysv_amd64_win64_argument_value){
        &fourth, sizeof(fourth), 4u, XB9_SYSV_AMD64_WIN64_VALUE_FLOAT32
    };
    values[4] = (xb9_sysv_amd64_win64_argument_value){
        &fifth, sizeof(fifth), 8u, XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    values[5] = (xb9_sysv_amd64_win64_argument_value){
        &sixth, sizeof(sixth), 8u, XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    values[6] = (xb9_sysv_amd64_win64_argument_value){
        &seventh, sizeof(seventh), 8u, XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };

    CHECK(build_frame(types, values, 7u, classifications, plans,
                      &signature, &frame));
    CHECK(frame.stack_argument_bytes == 24u);
    CHECK(frame.argument_transport[2] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT);
    CHECK(xb9_sysv_amd64_win64_invoke_frame(
        (xb9_sysv_amd64_win64_target)xb9_integer_stack_target,
        &frame, &result) == XB9_SYSV_AMD64_WIN64_INVOKE_OK);

    expected = first + (uintptr_t)(second * 10.0) +
        (uintptr_t)(third.floating * 100.0) + third.integer +
        (uintptr_t)(fourth * 1000.0) + fifth * 3u + sixth * 5u +
        (uintptr_t)(seventh * 7.0);
    CHECK(result.integer_rax == expected);
    return 0;
}

static int test_xmm0_return_capture(void) {
    const xb9_sysv_amd64_type *types[] = { &t_f64, &t_pointer, &t_f64 };
    xb9_sysv_amd64_classification classifications[3];
    xb9_sysv_amd64_argument_plan plans[3];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_argument_value values[3];
    xb9_sysv_amd64_win64_call_frame frame;
    xb9_sysv_amd64_win64_return_snapshot result;
    double first = 1.5, third = -2.25, observed = 0.0;
    uintptr_t second = 7u;

    values[0] = (xb9_sysv_amd64_win64_argument_value){
        &first, sizeof(first), 8u, XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };
    values[1] = (xb9_sysv_amd64_win64_argument_value){
        &second, sizeof(second), 8u, XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    values[2] = (xb9_sysv_amd64_win64_argument_value){
        &third, sizeof(third), 8u, XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };
    CHECK(build_frame(types, values, 3u, classifications, plans,
                      &signature, &frame));
    CHECK(xb9_sysv_amd64_win64_invoke_frame(
        (xb9_sysv_amd64_win64_target)xb9_floating_return_target,
        &frame, &result) == XB9_SYSV_AMD64_WIN64_INVOKE_OK);
    memcpy(&observed, result.sse_xmm0, sizeof(observed));
    CHECK(observed == 7.75);
    return 0;
}

static int test_invalid_dispatch_is_transactional(void) {
    xb9_sysv_amd64_win64_call_frame frame;
    xb9_sysv_amd64_win64_return_snapshot result, before;
    memset(&frame, 0, sizeof(frame));
    memset(&result, 0xA9, sizeof(result));
    before = result;

    CHECK(xb9_sysv_amd64_win64_invoke_frame(
        NULL, &frame, &result) ==
        XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_ARGUMENT);
    CHECK(memcmp(&result, &before, sizeof(result)) == 0);

    frame.argument_count = 5u;
    frame.stack_argument_bytes = 8u;
    CHECK(xb9_sysv_amd64_win64_invoke_frame(
        (xb9_sysv_amd64_win64_target)xb9_floating_return_target,
        &frame, &result) ==
        XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME);
    CHECK(memcmp(&result, &before, sizeof(result)) == 0);
    return 0;
}

int main(void) {
    int status;
    status = test_integer_dispatch_and_stack_arguments(); if (status) return status;
    status = test_xmm0_return_capture(); if (status) return status;
    status = test_invalid_dispatch_is_transactional(); if (status) return status;
    puts("XB9_103_WIN64_FRAME_DISPATCH_EXECUTES_TARGET_OK");
    puts("XB9_103_SHADOW_SPACE_STACK_SLOTS_AND_POSITIONAL_REGISTERS_OK");
    puts("XB9_103_RAX_AND_XMM0_RETURN_SNAPSHOTS_OK");
    puts("XB9_103_UNWIND_ALIGNED_FRAME_AND_VALIDATION_OK");
    return 0;
}
