#ifndef XB9_SYSV_AMD64_AGGREGATE_CLASSIFIER_H
#define XB9_SYSV_AMD64_AGGREGATE_CLASSIFIER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_SYSV_AMD64_MAX_EIGHTBYTES 4u
#define XB9_SYSV_AMD64_MAX_TYPE_DEPTH 32u

typedef enum xb9_sysv_amd64_type_kind {
    XB9_SYSV_AMD64_TYPE_INVALID = 0,
    XB9_SYSV_AMD64_TYPE_INTEGER,
    XB9_SYSV_AMD64_TYPE_POINTER,
    XB9_SYSV_AMD64_TYPE_FLOAT32,
    XB9_SYSV_AMD64_TYPE_FLOAT64,
    XB9_SYSV_AMD64_TYPE_VECTOR128,
    XB9_SYSV_AMD64_TYPE_VECTOR256,
    XB9_SYSV_AMD64_TYPE_STRUCT,
    XB9_SYSV_AMD64_TYPE_UNION,
    XB9_SYSV_AMD64_TYPE_ARRAY
} xb9_sysv_amd64_type_kind;

typedef enum xb9_sysv_amd64_eightbyte_class {
    XB9_SYSV_AMD64_CLASS_NO_CLASS = 0,
    XB9_SYSV_AMD64_CLASS_INTEGER,
    XB9_SYSV_AMD64_CLASS_SSE,
    XB9_SYSV_AMD64_CLASS_SSEUP,
    XB9_SYSV_AMD64_CLASS_MEMORY
} xb9_sysv_amd64_eightbyte_class;

typedef enum xb9_sysv_amd64_classifier_status {
    XB9_SYSV_AMD64_CLASSIFIER_OK = 0,
    XB9_SYSV_AMD64_CLASSIFIER_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE,
    XB9_SYSV_AMD64_CLASSIFIER_UNSUPPORTED_FEATURE
} xb9_sysv_amd64_classifier_status;

enum {
    XB9_SYSV_AMD64_FEATURE_NONE = 0u,
    XB9_SYSV_AMD64_FEATURE_AVX = 1u << 0
};

struct xb9_sysv_amd64_type;

typedef struct xb9_sysv_amd64_field {
    size_t offset;
    const struct xb9_sysv_amd64_type *type;
} xb9_sysv_amd64_field;

typedef struct xb9_sysv_amd64_type {
    xb9_sysv_amd64_type_kind kind;
    size_t size;
    size_t alignment;
    const xb9_sysv_amd64_field *fields;
    size_t field_count;
    const struct xb9_sysv_amd64_type *element_type;
    size_t element_count;
    size_t element_stride;
} xb9_sysv_amd64_type;

typedef struct xb9_sysv_amd64_classification {
    size_t type_size;
    size_t type_alignment;
    /* Number of class slots represented below (capped at four). For larger
     * objects, is_memory is set and all four slots are MEMORY. */
    uint8_t eightbyte_count;
    uint8_t is_memory;
    xb9_sysv_amd64_eightbyte_class
        eightbytes[XB9_SYSV_AMD64_MAX_EIGHTBYTES];
} xb9_sysv_amd64_classification;

/* Classify a C type layout according to the supported SysV AMD64 psABI
 * aggregate rules. The descriptor tree is caller-owned and must remain valid
 * for the duration of this call. On failure, *out_classification is unchanged.
 * Vector256 requires XB9_SYSV_AMD64_FEATURE_AVX. */
xb9_sysv_amd64_classifier_status xb9_sysv_amd64_classify_type(
    const xb9_sysv_amd64_type *type,
    uint32_t target_features,
    xb9_sysv_amd64_classification *out_classification);

const char *xb9_sysv_amd64_classifier_status_name(
    xb9_sysv_amd64_classifier_status status);

#ifdef __cplusplus
}
#endif

#endif
