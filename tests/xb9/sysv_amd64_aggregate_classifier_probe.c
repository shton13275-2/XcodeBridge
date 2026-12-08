#include "sysv_amd64_aggregate_classifier.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)
#define EXPECT_CLASS(result, index, expected) \
    ((result).eightbytes[(index)] == (expected))

static const xb9_sysv_amd64_type t_u8 = {
    XB9_SYSV_AMD64_TYPE_INTEGER, 1u, 1u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_u32 = {
    XB9_SYSV_AMD64_TYPE_INTEGER, 4u, 4u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_u64 = {
    XB9_SYSV_AMD64_TYPE_INTEGER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_ptr = {
    XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_f32 = {
    XB9_SYSV_AMD64_TYPE_FLOAT32, 4u, 4u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_f64 = {
    XB9_SYSV_AMD64_TYPE_FLOAT64, 8u, 8u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_vec128 = {
    XB9_SYSV_AMD64_TYPE_VECTOR128, 16u, 16u, NULL, 0u, NULL, 0u, 0u
};
static const xb9_sysv_amd64_type t_vec256 = {
    XB9_SYSV_AMD64_TYPE_VECTOR256, 32u, 32u, NULL, 0u, NULL, 0u, 0u
};

static int test_scalar_and_mixed_aggregate(void) {
    static const xb9_sysv_amd64_field mixed_fields[] = {
        {0u, &t_f64}, {8u, &t_ptr}
    };
    static const xb9_sysv_amd64_type mixed = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u,
        mixed_fields, 2u, NULL, 0u, 0u
    };
    xb9_sysv_amd64_classification result;

    memset(&result, 0xA5, sizeof(result));
    CHECK(xb9_sysv_amd64_classify_type(&t_u64, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.eightbyte_count == 1u && result.is_memory == 0u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_INTEGER));

    CHECK(xb9_sysv_amd64_classify_type(&mixed, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.eightbyte_count == 2u && result.is_memory == 0u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_SSE));
    CHECK(EXPECT_CLASS(result, 1u, XB9_SYSV_AMD64_CLASS_INTEGER));
    return 0;
}

static int test_nested_union_and_array(void) {
    static const xb9_sysv_amd64_field nested_fields[] = {
        {0u, &t_u32}, {4u, &t_f32}, {8u, &t_f32}
    };
    static const xb9_sysv_amd64_type nested = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 12u, 4u,
        nested_fields, 3u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_field union_fields[] = {
        {0u, &t_u64}, {0u, &t_f64}
    };
    static const xb9_sysv_amd64_type overlay = {
        XB9_SYSV_AMD64_TYPE_UNION, 8u, 8u,
        union_fields, 2u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_type float_array = {
        XB9_SYSV_AMD64_TYPE_ARRAY, 16u, 4u,
        NULL, 0u, &t_f32, 4u, 4u
    };
    xb9_sysv_amd64_classification result;

    CHECK(xb9_sysv_amd64_classify_type(&nested, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 0u && result.eightbyte_count == 2u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_INTEGER));
    CHECK(EXPECT_CLASS(result, 1u, XB9_SYSV_AMD64_CLASS_SSE));

    CHECK(xb9_sysv_amd64_classify_type(&overlay, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 0u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_INTEGER));

    CHECK(xb9_sysv_amd64_classify_type(&float_array, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 0u && result.eightbyte_count == 2u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_SSE));
    CHECK(EXPECT_CLASS(result, 1u, XB9_SYSV_AMD64_CLASS_SSE));
    return 0;
}

static int test_vector_and_memory_rules(void) {
    static const xb9_sysv_amd64_field three_double_fields[] = {
        {0u, &t_f64}, {8u, &t_f64}, {16u, &t_f64}
    };
    static const xb9_sysv_amd64_type three_doubles = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 24u, 8u,
        three_double_fields, 3u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_field unaligned_fields[] = {
        {0u, &t_u8}, {1u, &t_f64}
    };
    static const xb9_sysv_amd64_type unaligned = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 1u,
        unaligned_fields, 2u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_field packed_aligned_offset_fields[] = {
        {0u, &t_f64}
    };
    static const xb9_sysv_amd64_type packed_base = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 8u, 1u,
        packed_aligned_offset_fields, 1u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_type oversized = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 40u, 8u,
        NULL, 0u, NULL, 0u, 0u
    };
    xb9_sysv_amd64_classification result;

    CHECK(xb9_sysv_amd64_classify_type(&t_vec128, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 0u && result.eightbyte_count == 2u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_SSE));
    CHECK(EXPECT_CLASS(result, 1u, XB9_SYSV_AMD64_CLASS_SSEUP));

    CHECK(xb9_sysv_amd64_classify_type(&t_vec256, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_UNSUPPORTED_FEATURE);
    CHECK(xb9_sysv_amd64_classify_type(&t_vec256,
              XB9_SYSV_AMD64_FEATURE_AVX, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 0u && result.eightbyte_count == 4u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_SSE));
    CHECK(EXPECT_CLASS(result, 1u, XB9_SYSV_AMD64_CLASS_SSEUP));
    CHECK(EXPECT_CLASS(result, 2u, XB9_SYSV_AMD64_CLASS_SSEUP));
    CHECK(EXPECT_CLASS(result, 3u, XB9_SYSV_AMD64_CLASS_SSEUP));

    CHECK(xb9_sysv_amd64_classify_type(&three_doubles, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 1u);
    CHECK(EXPECT_CLASS(result, 0u, XB9_SYSV_AMD64_CLASS_MEMORY));
    CHECK(xb9_sysv_amd64_classify_type(&unaligned, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 1u);
    CHECK(xb9_sysv_amd64_classify_type(&packed_base, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 1u);
    CHECK(xb9_sysv_amd64_classify_type(&oversized, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_OK);
    CHECK(result.is_memory == 1u && result.eightbyte_count == 4u);
    CHECK(EXPECT_CLASS(result, 3u, XB9_SYSV_AMD64_CLASS_MEMORY));
    return 0;
}

static int test_rejection_is_transactional(void) {
    static const xb9_sysv_amd64_field invalid_fields[] = {
        {12u, &t_f64}
    };
    static const xb9_sysv_amd64_type invalid_layout = {
        XB9_SYSV_AMD64_TYPE_STRUCT, 16u, 8u,
        invalid_fields, 1u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_type invalid_pointer = {
        XB9_SYSV_AMD64_TYPE_POINTER, 4u, 4u,
        NULL, 0u, NULL, 0u, 0u
    };
    static const xb9_sysv_amd64_type invalid_array = {
        XB9_SYSV_AMD64_TYPE_ARRAY, 8u, 4u,
        NULL, 0u, &t_u32, 2u, 0u
    };
    xb9_sysv_amd64_type recursive;
    xb9_sysv_amd64_field recursive_field;
    xb9_sysv_amd64_classification result, before;

    memset(&result, 0x5A, sizeof(result));
    before = result;
    CHECK(xb9_sysv_amd64_classify_type(&invalid_layout, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE);
    CHECK(memcmp(&result, &before, sizeof(result)) == 0);
    CHECK(xb9_sysv_amd64_classify_type(&invalid_pointer, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE);
    CHECK(memcmp(&result, &before, sizeof(result)) == 0);
    CHECK(xb9_sysv_amd64_classify_type(&invalid_array, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE);
    CHECK(memcmp(&result, &before, sizeof(result)) == 0);

    memset(&recursive, 0, sizeof(recursive));
    recursive.kind = XB9_SYSV_AMD64_TYPE_STRUCT;
    recursive.size = 8u;
    recursive.alignment = 8u;
    recursive.fields = &recursive_field;
    recursive.field_count = 1u;
    recursive_field.offset = 0u;
    recursive_field.type = &recursive;
    CHECK(xb9_sysv_amd64_classify_type(&recursive, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE);
    CHECK(memcmp(&result, &before, sizeof(result)) == 0);

    CHECK(xb9_sysv_amd64_classify_type(NULL, 0u, &result) ==
          XB9_SYSV_AMD64_CLASSIFIER_INVALID_ARGUMENT);
    CHECK(xb9_sysv_amd64_classify_type(&t_u64, 0u, NULL) ==
          XB9_SYSV_AMD64_CLASSIFIER_INVALID_ARGUMENT);
    return 0;
}

int main(void) {
    int status;
    status = test_scalar_and_mixed_aggregate(); if (status != 0) return status;
    status = test_nested_union_and_array(); if (status != 0) return status;
    status = test_vector_and_memory_rules(); if (status != 0) return status;
    status = test_rejection_is_transactional(); if (status != 0) return status;
    puts("XB9_98_SYSV_AMD64_AGGREGATE_CLASSIFIER_OK");
    puts("XB9_98_INTEGER_SSE_MIXED_NESTED_UNION_ARRAY_CLASSES_OK");
    puts("XB9_98_VECTOR_SSEUP_AVX_AND_MEMORY_FALLBACK_OK");
    puts("XB9_98_INVALID_LAYOUT_REJECTION_IS_TRANSACTIONAL_OK");
    return 0;
}
