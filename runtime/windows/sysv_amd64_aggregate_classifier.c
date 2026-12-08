#include "sysv_amd64_aggregate_classifier.h"

#include <string.h>

typedef struct xb9_sysv_amd64_work {
    xb9_sysv_amd64_eightbyte_class
        classes[XB9_SYSV_AMD64_MAX_EIGHTBYTES];
    size_t root_size;
    uint32_t target_features;
    int is_memory;
} xb9_sysv_amd64_work;

static int xb9_is_power_of_two(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static xb9_sysv_amd64_eightbyte_class xb9_merge_class(
    xb9_sysv_amd64_eightbyte_class left,
    xb9_sysv_amd64_eightbyte_class right) {
    if (left == right) return left;
    if (left == XB9_SYSV_AMD64_CLASS_NO_CLASS) return right;
    if (right == XB9_SYSV_AMD64_CLASS_NO_CLASS) return left;
    if (left == XB9_SYSV_AMD64_CLASS_MEMORY ||
        right == XB9_SYSV_AMD64_CLASS_MEMORY)
        return XB9_SYSV_AMD64_CLASS_MEMORY;
    if (left == XB9_SYSV_AMD64_CLASS_INTEGER ||
        right == XB9_SYSV_AMD64_CLASS_INTEGER)
        return XB9_SYSV_AMD64_CLASS_INTEGER;
    /* SSE and SSEUP share a vector register; a mixed merge becomes SSE. */
    return XB9_SYSV_AMD64_CLASS_SSE;
}

static void xb9_mark_memory(xb9_sysv_amd64_work *work) {
    work->is_memory = 1;
}

static int xb9_add_class(xb9_sysv_amd64_work *work,
                         size_t offset,
                         size_t size,
                         xb9_sysv_amd64_eightbyte_class value) {
    size_t first, last, index;
    if (size == 0u || offset > work->root_size ||
        size > work->root_size - offset)
        return 0;
    first = offset / 8u;
    last = (offset + size - 1u) / 8u;
    if (last >= XB9_SYSV_AMD64_MAX_EIGHTBYTES) {
        xb9_mark_memory(work);
        return 1;
    }
    for (index = first; index <= last; ++index)
        work->classes[index] = xb9_merge_class(work->classes[index], value);
    return 1;
}

static int xb9_validate_common(const xb9_sysv_amd64_type *type) {
    return type != NULL && type->size != 0u &&
           xb9_is_power_of_two(type->alignment);
}

static int xb9_has_no_children(const xb9_sysv_amd64_type *type) {
    return type->fields == NULL && type->field_count == 0u &&
           type->element_type == NULL && type->element_count == 0u &&
           type->element_stride == 0u;
}

static int xb9_walk_type(const xb9_sysv_amd64_type *type,
                         size_t base_offset,
                         unsigned depth,
                         xb9_sysv_amd64_work *work) {
    size_t index;
    if (!xb9_validate_common(type) || depth > XB9_SYSV_AMD64_MAX_TYPE_DEPTH ||
        type->kind <= XB9_SYSV_AMD64_TYPE_INVALID ||
        type->kind > XB9_SYSV_AMD64_TYPE_ARRAY)
        return 0;
    if (base_offset > work->root_size ||
        type->size > work->root_size - base_offset)
        return 0;

    /* Objects larger than four eightbytes always require memory. */
    if (type->size > 32u) {
        xb9_mark_memory(work);
        return 1;
    }

    switch (type->kind) {
    case XB9_SYSV_AMD64_TYPE_INTEGER:
        if (!xb9_has_no_children(type) ||
            (type->size != 1u && type->size != 2u &&
             type->size != 4u && type->size != 8u) ||
            type->alignment != type->size)
            return 0;
        return xb9_add_class(work, base_offset, type->size,
                             XB9_SYSV_AMD64_CLASS_INTEGER);

    case XB9_SYSV_AMD64_TYPE_POINTER:
        if (!xb9_has_no_children(type) ||
            type->size != 8u || type->alignment != 8u) return 0;
        return xb9_add_class(work, base_offset, type->size,
                             XB9_SYSV_AMD64_CLASS_INTEGER);

    case XB9_SYSV_AMD64_TYPE_FLOAT32:
        if (!xb9_has_no_children(type) ||
            type->size != 4u || type->alignment != 4u) return 0;
        return xb9_add_class(work, base_offset, type->size,
                             XB9_SYSV_AMD64_CLASS_SSE);

    case XB9_SYSV_AMD64_TYPE_FLOAT64:
        if (!xb9_has_no_children(type) ||
            type->size != 8u || type->alignment != 8u) return 0;
        return xb9_add_class(work, base_offset, type->size,
                             XB9_SYSV_AMD64_CLASS_SSE);

    case XB9_SYSV_AMD64_TYPE_VECTOR128:
        if (!xb9_has_no_children(type) ||
            type->size != 16u || type->alignment != 16u ||
            base_offset % 16u != 0u)
            return 0;
        if (!xb9_add_class(work, base_offset, 8u,
                           XB9_SYSV_AMD64_CLASS_SSE) ||
            !xb9_add_class(work, base_offset + 8u, 8u,
                           XB9_SYSV_AMD64_CLASS_SSEUP))
            return 0;
        return 1;

    case XB9_SYSV_AMD64_TYPE_VECTOR256:
        if (!xb9_has_no_children(type) ||
            type->size != 32u || type->alignment != 32u ||
            base_offset % 32u != 0u)
            return 0;
        if ((work->target_features & XB9_SYSV_AMD64_FEATURE_AVX) == 0u)
            return -1;
        for (index = 0u; index < 4u; ++index) {
            xb9_sysv_amd64_eightbyte_class cls =
                index == 0u ? XB9_SYSV_AMD64_CLASS_SSE
                            : XB9_SYSV_AMD64_CLASS_SSEUP;
            if (!xb9_add_class(work, base_offset + index * 8u, 8u, cls))
                return 0;
        }
        return 1;

    case XB9_SYSV_AMD64_TYPE_STRUCT:
    case XB9_SYSV_AMD64_TYPE_UNION:
        if (type->fields == NULL || type->field_count == 0u ||
            type->element_type != NULL || type->element_count != 0u ||
            type->element_stride != 0u)
            return 0;
        for (index = 0u; index < type->field_count; ++index) {
            const xb9_sysv_amd64_field *field = &type->fields[index];
            if (field->type == NULL ||
                field->offset > type->size ||
                field->type->size > type->size - field->offset)
                return 0;
            if (type->kind == XB9_SYSV_AMD64_TYPE_UNION &&
                field->offset != 0u)
                return 0;
            if (!xb9_is_power_of_two(field->type->alignment)) return 0;
            if (type->alignment < field->type->alignment ||
                (base_offset + field->offset) % field->type->alignment != 0u) {
                xb9_mark_memory(work);
                continue;
            }
            {
                int child_status = xb9_walk_type(
                    field->type, base_offset + field->offset, depth + 1u, work);
                if (child_status <= 0) return child_status;
            }
        }
        return 1;

    case XB9_SYSV_AMD64_TYPE_ARRAY:
        if (type->fields != NULL || type->field_count != 0u ||
            type->element_type == NULL || type->element_count == 0u ||
            !xb9_validate_common(type->element_type) ||
            type->alignment < type->element_type->alignment ||
            type->element_stride == 0u ||
            type->element_stride < type->element_type->size ||
            !xb9_is_power_of_two(type->element_type->alignment) ||
            type->element_stride % type->element_type->alignment != 0u ||
            type->element_count > type->size / type->element_stride ||
            type->element_count * type->element_stride != type->size)
            return 0;
        for (index = 0u; index < type->element_count; ++index) {
            int child_status = xb9_walk_type(
                type->element_type,
                base_offset + index * type->element_stride,
                depth + 1u, work);
            if (child_status <= 0) return child_status;
        }
        return 1;

    case XB9_SYSV_AMD64_TYPE_INVALID:
    default:
        return 0;
    }
}

static int xb9_finalize_classes(xb9_sysv_amd64_work *work,
                                size_t eightbyte_count) {
    size_t index;
    if (work->is_memory) return 1;

    /* Post-merge cleanup from the SysV AMD64 psABI. */
    for (index = 0u; index < eightbyte_count; ++index) {
        if (work->classes[index] == XB9_SYSV_AMD64_CLASS_SSEUP &&
            (index == 0u ||
             (work->classes[index - 1u] != XB9_SYSV_AMD64_CLASS_SSE &&
              work->classes[index - 1u] != XB9_SYSV_AMD64_CLASS_SSEUP)))
            work->classes[index] = XB9_SYSV_AMD64_CLASS_SSE;
    }

    /* More than two eightbytes is register-passed only as one vector. */
    if (eightbyte_count > 2u) {
        if (work->classes[0] != XB9_SYSV_AMD64_CLASS_SSE) {
            xb9_mark_memory(work);
        } else {
            for (index = 1u; index < eightbyte_count; ++index) {
                if (work->classes[index] != XB9_SYSV_AMD64_CLASS_SSEUP) {
                    xb9_mark_memory(work);
                    break;
                }
            }
        }
    }
    return 1;
}

xb9_sysv_amd64_classifier_status xb9_sysv_amd64_classify_type(
    const xb9_sysv_amd64_type *type,
    uint32_t target_features,
    xb9_sysv_amd64_classification *out_classification) {
    xb9_sysv_amd64_work work;
    xb9_sysv_amd64_classification result;
    size_t eightbyte_count;
    int walk_status;

    if (type == NULL || out_classification == NULL)
        return XB9_SYSV_AMD64_CLASSIFIER_INVALID_ARGUMENT;
    if (!xb9_validate_common(type) ||
        type->kind <= XB9_SYSV_AMD64_TYPE_INVALID ||
        type->kind > XB9_SYSV_AMD64_TYPE_ARRAY)
        return XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE;
    if ((target_features & ~((uint32_t)XB9_SYSV_AMD64_FEATURE_AVX)) != 0u)
        return XB9_SYSV_AMD64_CLASSIFIER_UNSUPPORTED_FEATURE;

    memset(&work, 0, sizeof(work));
    work.root_size = type->size;
    work.target_features = target_features;
    eightbyte_count = 1u + ((type->size - 1u) / 8u);
    if (eightbyte_count > XB9_SYSV_AMD64_MAX_EIGHTBYTES)
        eightbyte_count = XB9_SYSV_AMD64_MAX_EIGHTBYTES;

    if (type->size > 32u) {
        work.is_memory = 1;
    } else {
        walk_status = xb9_walk_type(type, 0u, 0u, &work);
        if (walk_status == -1)
            return XB9_SYSV_AMD64_CLASSIFIER_UNSUPPORTED_FEATURE;
        if (walk_status == 0)
            return XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE;
        (void)xb9_finalize_classes(&work, eightbyte_count);
    }

    memset(&result, 0, sizeof(result));
    result.type_size = type->size;
    result.type_alignment = type->alignment;
    result.eightbyte_count = (uint8_t)eightbyte_count;
    result.is_memory = (uint8_t)(work.is_memory != 0);
    if (work.is_memory) {
        for (size_t index = 0u; index < eightbyte_count; ++index)
            result.eightbytes[index] = XB9_SYSV_AMD64_CLASS_MEMORY;
    } else {
        for (size_t index = 0u; index < eightbyte_count; ++index)
            result.eightbytes[index] = work.classes[index];
    }
    *out_classification = result;
    return XB9_SYSV_AMD64_CLASSIFIER_OK;
}

const char *xb9_sysv_amd64_classifier_status_name(
    xb9_sysv_amd64_classifier_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_CLASSIFIER_OK: return "ok";
    case XB9_SYSV_AMD64_CLASSIFIER_INVALID_ARGUMENT: return "invalid-argument";
    case XB9_SYSV_AMD64_CLASSIFIER_INVALID_TYPE: return "invalid-type";
    case XB9_SYSV_AMD64_CLASSIFIER_UNSUPPORTED_FEATURE:
        return "unsupported-feature";
    default: return "unknown";
    }
}
