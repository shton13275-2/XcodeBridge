#include "sysv_amd64_entry_capture.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

#if defined(__clang__) || defined(__GNUC__)
#define XB9_NOINLINE __attribute__((noinline))
#else
#define XB9_NOINLINE
#endif

typedef struct xb9_test_mixed_value {
    double floating;
    uintptr_t integer;
} xb9_test_mixed_value;

static const xb9_sysv_amd64_type t_pointer = {
    XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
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

extern uintptr_t xb9_test_call_sysv_capture_mixed(
    void *entry, xb9_sysv_amd64_entry_context *context,
    uintptr_t first, const double *second,
    const xb9_test_mixed_value *third, const uintptr_t *fourth);

extern uintptr_t xb9_test_call_sysv_capture_nine(
    void *entry, xb9_sysv_amd64_entry_context *context,
    const uintptr_t arguments[9]);

extern double xb9_test_call_sysv_capture_double(
    void *entry, xb9_sysv_amd64_entry_context *context, double value);

static XB9_NOINLINE uintptr_t xb9_host_mixed_callback(
    uintptr_t first, double second,
    const xb9_test_mixed_value *third, uintptr_t fourth) {
    return first + (uintptr_t)(second * 10.0) +
        (uintptr_t)(third->floating * 100.0) + third->integer + fourth * 7u;
}

static XB9_NOINLINE uintptr_t xb9_host_nine_callback(
    uintptr_t a1, uintptr_t a2, uintptr_t a3,
    uintptr_t a4, uintptr_t a5, uintptr_t a6,
    uintptr_t a7, uintptr_t a8, uintptr_t a9) {
    return a1 + 2u * a2 + 3u * a3 + 4u * a4 + 5u * a5 +
        6u * a6 + 7u * a7 + 8u * a8 + 9u * a9;
}

static XB9_NOINLINE double xb9_host_double_callback(double value) {
    return value * 1.5 + 0.75;
}

static int prepare_signature(
    const xb9_sysv_amd64_type *const *types,
    size_t count,
    xb9_sysv_amd64_classification *classifications,
    xb9_sysv_amd64_argument_plan *plans,
    xb9_sysv_amd64_stack_argument_placement *placements,
    size_t *placement_count,
    xb9_sysv_amd64_signature_plan *signature) {
    size_t index;
    for (index = 0u; index < count; ++index) {
        if (xb9_sysv_amd64_classify_type(types[index], 0u,
                                        &classifications[index]) !=
            XB9_SYSV_AMD64_CLASSIFIER_OK)
            return 0;
    }
    return xb9_sysv_amd64_plan_signature(
        classifications, count, NULL, plans, count,
        placements, XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS,
        placement_count, signature) ==
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK;
}

static int test_live_mixed_register_capture(void) {
    const xb9_sysv_amd64_type *types[] = {
        &t_pointer, &t_f64, &t_mixed, &t_pointer
    };
    xb9_sysv_amd64_classification classifications[4], return_classification;
    xb9_sysv_amd64_argument_plan plans[4];
    xb9_sysv_amd64_stack_argument_placement placements[4];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind kinds[4] = {
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER,
        XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64,
        XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE,
        XB9_SYSV_AMD64_WIN64_VALUE_INTEGER
    };
    xb9_sysv_amd64_entry_context context;
    size_t placement_count = 0u;
    uintptr_t first = 13u, fourth = 17u, expected, observed;
    double second = 2.5;
    xb9_test_mixed_value third = {3.75, (uintptr_t)0x12345678U};

    CHECK(prepare_signature(types, 4u, classifications, plans,
                            placements, &placement_count, &signature));
    CHECK(xb9_sysv_amd64_classify_type(
        &t_pointer, 0u, &return_classification) ==
        XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(xb9_sysv_amd64_entry_context_initialize(
        &context, (xb9_sysv_amd64_win64_target)xb9_host_mixed_callback,
        classifications, plans, placements, placement_count, &signature,
        &return_classification, kinds, 4u) ==
        XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);

    observed = xb9_test_call_sysv_capture_mixed(
        (void *)xb9_sysv_amd64_sysv_entry_gateway, &context,
        first, &second, &third, &fourth);
    expected = first + (uintptr_t)(second * 10.0) +
        (uintptr_t)(third.floating * 100.0) + third.integer + fourth * 7u;
    CHECK(observed == expected);
    CHECK(context.status == XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);
    CHECK(context.incoming.integer_registers[0] == first);
    CHECK(context.incoming.integer_registers[1] == third.integer);
    CHECK(context.incoming.integer_registers[2] == fourth);
    CHECK(memcmp(context.argument_bytes[2], &third, sizeof(third)) == 0);
    CHECK(context.win64_frame.argument_transport[2] ==
          XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT);
    return 0;
}

static int test_live_stack_argument_capture(void) {
    const xb9_sysv_amd64_type *types[9];
    xb9_sysv_amd64_classification classifications[9], return_classification;
    xb9_sysv_amd64_argument_plan plans[9];
    xb9_sysv_amd64_stack_argument_placement placements[9];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind kinds[9];
    xb9_sysv_amd64_entry_context context;
    size_t placement_count = 0u, index;
    uintptr_t args[9] = {
        101u, 103u, 107u, 109u, 113u, 127u, 131u, 137u, 139u
    };
    uintptr_t expected, observed;

    for (index = 0u; index < 9u; ++index) {
        types[index] = &t_pointer;
        kinds[index] = XB9_SYSV_AMD64_WIN64_VALUE_INTEGER;
    }
    CHECK(prepare_signature(types, 9u, classifications, plans,
                            placements, &placement_count, &signature));
    CHECK(placement_count == 3u);
    CHECK(placements[0].argument_index == 6u &&
          placements[0].stack_offset == 0u);
    CHECK(placements[1].argument_index == 7u &&
          placements[1].stack_offset == 8u);
    CHECK(placements[2].argument_index == 8u &&
          placements[2].stack_offset == 16u);
    CHECK(xb9_sysv_amd64_classify_type(
        &t_pointer, 0u, &return_classification) ==
        XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(xb9_sysv_amd64_entry_context_initialize(
        &context, (xb9_sysv_amd64_win64_target)xb9_host_nine_callback,
        classifications, plans, placements, placement_count, &signature,
        &return_classification, kinds, 9u) ==
        XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);

    observed = xb9_test_call_sysv_capture_nine(
        (void *)xb9_sysv_amd64_sysv_entry_gateway, &context, args);
    expected = args[0] + 2u * args[1] + 3u * args[2] +
        4u * args[3] + 5u * args[4] + 6u * args[5] +
        7u * args[6] + 8u * args[7] + 9u * args[8];
    CHECK(observed == expected);
    CHECK(context.status == XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);
    for (index = 0u; index < 6u; ++index)
        CHECK(context.incoming.integer_registers[index] == args[index]);
    CHECK(memcmp(context.argument_bytes[6], &args[6], sizeof(uintptr_t)) == 0);
    CHECK(memcmp(context.argument_bytes[7], &args[7], sizeof(uintptr_t)) == 0);
    CHECK(memcmp(context.argument_bytes[8], &args[8], sizeof(uintptr_t)) == 0);
    return 0;
}

static int test_scalar_floating_return_capture(void) {
    const xb9_sysv_amd64_type *types[] = { &t_f64 };
    xb9_sysv_amd64_classification classifications[1], return_classification;
    xb9_sysv_amd64_argument_plan plans[1];
    xb9_sysv_amd64_stack_argument_placement placements[1];
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind kinds[1] = {
        XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64
    };
    xb9_sysv_amd64_entry_context context;
    size_t placement_count = 0u;
    double value = 5.5, expected, observed;

    CHECK(prepare_signature(types, 1u, classifications, plans,
                            placements, &placement_count, &signature));
    CHECK(xb9_sysv_amd64_classify_type(
        &t_f64, 0u, &return_classification) ==
        XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(xb9_sysv_amd64_entry_context_initialize(
        &context, (xb9_sysv_amd64_win64_target)xb9_host_double_callback,
        classifications, plans, placements, placement_count, &signature,
        &return_classification, kinds, 1u) ==
        XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);

    observed = xb9_test_call_sysv_capture_double(
        (void *)xb9_sysv_amd64_sysv_entry_gateway, &context, value);
    expected = value * 1.5 + 0.75;
    CHECK(observed == expected);
    CHECK(context.status == XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);
    CHECK(memcmp(context.argument_bytes[0], &value, sizeof(value)) == 0);
    return 0;
}

static int test_unsupported_return_rejected(void) {
    xb9_sysv_amd64_entry_context context;
    xb9_sysv_amd64_classification classification;
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind unused_kind = XB9_SYSV_AMD64_WIN64_VALUE_INTEGER;
    CHECK(xb9_sysv_amd64_classify_type(
        &t_pointer, 0u, &classification) == XB9_SYSV_AMD64_CLASSIFIER_OK);
    memset(&signature, 0, sizeof(signature));
    signature.stack_area.alignment = 16u;
    CHECK(xb9_sysv_amd64_entry_context_initialize(
        &context, (xb9_sysv_amd64_win64_target)xb9_host_nine_callback,
        NULL, NULL, NULL, 0u, &signature,
        &classification, &unused_kind, 0u) ==
        XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);
    classification.is_memory = 1u;
    CHECK(xb9_sysv_amd64_entry_context_initialize(
        &context, (xb9_sysv_amd64_win64_target)xb9_host_nine_callback,
        NULL, NULL, NULL, 0u, &signature,
        &classification, &unused_kind, 0u) ==
        XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_RETURN);
    return 0;
}

int main(void) {
    int status;
    status = test_live_mixed_register_capture(); if (status) return status;
    status = test_live_stack_argument_capture(); if (status) return status;
    status = test_scalar_floating_return_capture(); if (status) return status;
    status = test_unsupported_return_rejected(); if (status) return status;
    puts("XB9_104_LIVE_SYSV_GP_AND_XMM_ENTRY_CAPTURE_OK");
    puts("XB9_104_MIXED_AGGREGATE_EIGHTBYTE_RECONSTRUCTION_OK");
    puts("XB9_104_REAL_SYSV_STACK_ARGUMENTS_TO_WIN64_TARGET_OK");
    puts("XB9_104_SCALAR_FLOAT_RETURN_XMM0_PROPAGATION_OK");
    puts("XB9_104_RETURN_BOUNDARY_AND_SIGNATURE_VALIDATION_OK");
    return 0;
}
