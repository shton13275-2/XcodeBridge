#include "macho_dylib_runtime_adapter.h"
#include "macho_runtime_classic_binding.h"
#include "macho_runtime_chained_rebase.h"
#include "macho_runtime_chained_binding.h"

#include <string.h>

static int xb_macho_dylib_runtime_plans_equal(
    const xb_macho_dylib_image_plan *left,
    const xb_macho_dylib_image_plan *right) {
    if (left == NULL || right == NULL ||
        left->format_version != XB_MACHO_DYLIB_PLAN_VERSION ||
        right->format_version != XB_MACHO_DYLIB_PLAN_VERSION ||
        left->segment_count == 0u ||
        left->segment_count > XB_MACHO_DYLIB_MAX_SEGMENTS ||
        left->segment_count != right->segment_count ||
        left->minimum_vm_address != right->minimum_vm_address ||
        left->maximum_vm_address != right->maximum_vm_address ||
        left->allocation_size != right->allocation_size ||
        left->rebase_stream_offset != right->rebase_stream_offset ||
        left->rebase_stream_size != right->rebase_stream_size ||
        left->chained_fixups_offset != right->chained_fixups_offset ||
        left->chained_fixups_size != right->chained_fixups_size ||
        left->chained_pointer_count != right->chained_pointer_count ||
        left->chained_bind_count != right->chained_bind_count ||
        left->chained_rebase_count != right->chained_rebase_count ||
        left->dependency_count != right->dependency_count ||
        left->chained_text_vm_address != right->chained_text_vm_address ||
        memcmp(left->install_name, right->install_name,
               sizeof(left->install_name)) != 0)
        return 0;

    return memcmp(left->segments, right->segments,
                  left->segment_count * sizeof(left->segments[0])) == 0;
}

xb_macho_dylib_map_status xb_macho_dylib_runtime_image_prepare(
    xb_macho_dylib_runtime_image *image,
    const uint8_t *file_bytes,
    size_t file_size) {
    xb_macho_dylib_map_status status;

    if (image == NULL) return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;
    memset(image, 0, sizeof(*image));
    if (file_bytes == NULL || file_size == 0u)
        return XB_MACHO_DYLIB_MAP_INVALID_ARGUMENT;

    status = xb_macho_validate_dylib_image(
        file_bytes, file_size, &image->validated_plan);
    if (status != XB_MACHO_DYLIB_MAP_OK) {
        memset(image, 0, sizeof(*image));
        return status;
    }

    image->file_bytes = file_bytes;
    image->file_size = file_size;
    return XB_MACHO_DYLIB_MAP_OK;
}

int xb_macho_dylib_runtime_image_release(
    xb_macho_dylib_runtime_image *image) {
    if (image == NULL) return 0;
    return xb_macho_unmap_dylib_image(&image->mapped_image);
}

static int xb_macho_dylib_runtime_validate(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec) {
    xb_macho_dylib_runtime_image *image;
    xb_macho_dylib_image_plan current_plan;
    xb_macho_dylib_map_status status;

    (void)operation_context;
    (void)image_index;
    if (spec == NULL || spec->install_name == NULL ||
        spec->user_context == NULL)
        return 0;

    image = (xb_macho_dylib_runtime_image *)spec->user_context;
    if (image->file_bytes == NULL || image->file_size == 0u ||
        image->mapped_image.allocation != NULL ||
        memchr(image->validated_plan.install_name, '\0',
               sizeof(image->validated_plan.install_name)) == NULL ||
        strcmp(spec->install_name, image->validated_plan.install_name) != 0)
        return 0;

    status = xb_macho_validate_dylib_image(
        image->file_bytes, image->file_size, &current_plan);
    if (status != XB_MACHO_DYLIB_MAP_OK) return 0;

    return xb_macho_dylib_runtime_plans_equal(
        &image->validated_plan, &current_plan);
}

static int xb_macho_dylib_runtime_map(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void **image_handle) {
    xb_macho_dylib_runtime_image *image;
    xb_macho_dylib_map_status status;

    (void)operation_context;
    (void)image_index;
    if (image_handle == NULL) return XB_MACHO_RUNTIME_MAP_NO_RESOURCE;
    *image_handle = NULL;
    if (spec == NULL || spec->user_context == NULL)
        return XB_MACHO_RUNTIME_MAP_NO_RESOURCE;

    image = (xb_macho_dylib_runtime_image *)spec->user_context;
    status = xb_macho_map_validated_dylib_image(
        image->file_bytes, image->file_size,
        &image->validated_plan, &image->mapped_image);

    if (status == XB_MACHO_DYLIB_MAP_OK &&
        image->mapped_image.allocation != NULL) {
        *image_handle = &image->mapped_image;
        return XB_MACHO_RUNTIME_MAP_COMPLETE;
    }

    if (status == XB_MACHO_DYLIB_MAP_CLEANUP_FAILED &&
        image->mapped_image.allocation != NULL) {
        *image_handle = &image->mapped_image;
        return XB_MACHO_RUNTIME_MAP_PARTIAL;
    }

    return XB_MACHO_RUNTIME_MAP_NO_RESOURCE;
}

static int xb_macho_dylib_runtime_bind(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void *image_handle) {
    xb_macho_dylib_runtime_image *image;

    if (spec == NULL || spec->user_context == NULL)
        return 0;

    image = (xb_macho_dylib_runtime_image *)spec->user_context;
    if (image_handle != &image->mapped_image ||
        image->mapped_image.allocation == NULL ||
        image->mapped_image.segment_count !=
            image->validated_plan.segment_count)
        return 0;

    if (!xb_macho_apply_chained_rebases(image)) return 0;
    if (!xb_macho_bind_chained_runtime_image(
            operation_context, image_index, spec, image_handle))
        return 0;

    return xb_macho_bind_classic_runtime_image(
        operation_context, image_index, spec, image_handle);
}

static int xb_macho_dylib_runtime_unmap(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void *image_handle) {
    xb_macho_dylib_runtime_image *image;

    (void)operation_context;
    (void)image_index;
    if (spec == NULL || spec->user_context == NULL)
        return 0;

    image = (xb_macho_dylib_runtime_image *)spec->user_context;
    if (image_handle != &image->mapped_image) return 0;
    return xb_macho_dylib_runtime_image_release(image);
}

static const xb_macho_runtime_ops xb_macho_dylib_runtime_operations = {
    xb_macho_dylib_runtime_validate,
    xb_macho_dylib_runtime_map,
    xb_macho_dylib_runtime_bind,
    xb_macho_dylib_runtime_unmap
};

const xb_macho_runtime_ops *xb_macho_dylib_runtime_adapter_ops(void) {
    return &xb_macho_dylib_runtime_operations;
}
