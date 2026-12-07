#include "macho_runtime_transaction.h"

#include <stdio.h>
#include <string.h>

#define EVENT_CAPACITY 64u
#define TOKEN_COUNT 4u

typedef struct probe_event {
    char operation;
    uint32_t image_index;
} probe_event;

typedef struct probe_context {
    probe_event events[EVENT_CAPACITY];
    size_t event_count;
    uint32_t fail_validation;
    uint32_t fail_map;
    uint32_t fail_bind;
    uint32_t fail_unmap;
    uint32_t partial_map;
    int unexpected_partial_outcome;
    int tokens[TOKEN_COUNT];
} probe_context;

static const xb_macho_runtime_image_spec images[TOKEN_COUNT] = {
    { "@rpath/App", NULL },
    { "@rpath/LibraryA", NULL },
    { "@rpath/LibraryB", NULL },
    { "@rpath/Core", NULL }
};

static const xb_dyld_graph_edge edges[4] = {
    { 0u, 1u }, { 0u, 2u }, { 1u, 3u }, { 2u, 3u }
};

static void reset_context(probe_context *context) {
    size_t i;
    memset(context, 0, sizeof(*context));
    context->fail_validation = XB_MACHO_RUNTIME_NO_IMAGE;
    context->fail_map = XB_MACHO_RUNTIME_NO_IMAGE;
    context->fail_bind = XB_MACHO_RUNTIME_NO_IMAGE;
    context->fail_unmap = XB_MACHO_RUNTIME_NO_IMAGE;
    context->partial_map = XB_MACHO_RUNTIME_NO_IMAGE;
    context->unexpected_partial_outcome = 0;
    for (i = 0u; i < TOKEN_COUNT; ++i) context->tokens[i] = (int)i + 1;
}

static int record_event(probe_context *context, char operation,
                        uint32_t image_index) {
    if (context->event_count >= EVENT_CAPACITY) return 0;
    context->events[context->event_count].operation = operation;
    context->events[context->event_count].image_index = image_index;
    ++context->event_count;
    return 1;
}

static int validate_image(void *opaque, uint32_t index,
                          const xb_macho_runtime_image_spec *image) {
    probe_context *context = (probe_context *)opaque;
    if (image == NULL || image->install_name == NULL ||
        index >= TOKEN_COUNT || !record_event(context, 'V', index))
        return 0;
    return index != context->fail_validation;
}

static int map_image(void *opaque, uint32_t index,
                     const xb_macho_runtime_image_spec *image,
                     void **image_handle) {
    probe_context *context = (probe_context *)opaque;
    if (image == NULL || image->install_name == NULL || image_handle == NULL ||
        index >= TOKEN_COUNT || !record_event(context, 'M', index))
        return 0;
    if (index == context->fail_map) {
        if (index == context->partial_map) {
            *image_handle = (void *)&context->tokens[index];
            return context->unexpected_partial_outcome
                ? 77 : XB_MACHO_RUNTIME_MAP_PARTIAL;
        }
        return XB_MACHO_RUNTIME_MAP_NO_RESOURCE;
    }
    *image_handle = (void *)&context->tokens[index];
    return XB_MACHO_RUNTIME_MAP_COMPLETE;
}

static int bind_image(void *opaque, uint32_t index,
                      const xb_macho_runtime_image_spec *image,
                      void *image_handle) {
    probe_context *context = (probe_context *)opaque;
    if (image == NULL || image->install_name == NULL || index >= TOKEN_COUNT ||
        image_handle != (void *)&context->tokens[index] ||
        !record_event(context, 'B', index))
        return 0;
    return index != context->fail_bind;
}

static int unmap_image(void *opaque, uint32_t index,
                       const xb_macho_runtime_image_spec *image,
                       void *image_handle) {
    probe_context *context = (probe_context *)opaque;
    if (image == NULL || image->install_name == NULL || index >= TOKEN_COUNT ||
        image_handle != (void *)&context->tokens[index] ||
        !record_event(context, 'U', index))
        return 0;
    return index != context->fail_unmap;
}

static const xb_macho_runtime_ops operations = {
    validate_image, map_image, bind_image, unmap_image
};

static int expect_events(const probe_context *context,
                         const char *operations_expected,
                         const uint32_t *indices,
                         size_t expected_count) {
    size_t i;
    if (context->event_count != expected_count ||
        strlen(operations_expected) != expected_count)
        return 0;
    for (i = 0u; i < expected_count; ++i) {
        if (context->events[i].operation != operations_expected[i] ||
            context->events[i].image_index != indices[i])
            return 0;
    }
    return 1;
}

int main(void) {
    probe_context context;
    xb_macho_runtime_result result;
    xb_macho_runtime_status status;

    {
        static const uint32_t expected_indices[] = {
            0u, 1u, 2u, 3u, 3u, 1u, 2u, 0u, 3u, 1u, 2u, 0u
        };
        reset_context(&context);
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_OK ||
            result.order_count != 4u ||
            result.dependency_order[0] != 3u ||
            result.dependency_order[1] != 1u ||
            result.dependency_order[2] != 2u ||
            result.dependency_order[3] != 0u ||
            result.validated_count != 4u || result.mapped_count != 4u ||
            result.bound_count != 4u || result.rollback_count != 0u ||
            result.mapped_after_return_count != 4u ||
            result.images[0].last_lifecycle_state != XB_IMAGE_BOUND ||
            result.images[0].mapped == 0u || result.images[0].bound == 0u ||
            !expect_events(&context, "VVVVMMMMBBBB",
                expected_indices, 12u))
            return 1;
    }

    {
        static const uint32_t expected_indices[] = { 0u, 1u };
        reset_context(&context);
        context.fail_validation = 1u;
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_VALIDATION_FAILED ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_VALIDATE ||
            result.failed_image_index != 1u ||
            result.validated_count != 1u || result.mapped_count != 0u ||
            result.rollback_count != 0u ||
            !expect_events(&context, "VV", expected_indices, 2u))
            return 2;
    }

    {
        static const uint32_t expected_indices[] = {
            0u, 1u, 2u, 3u, 3u, 1u, 2u, 1u, 3u
        };
        reset_context(&context);
        context.fail_map = 2u;
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_MAP_FAILED ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_MAP ||
            result.failed_image_index != 2u ||
            result.mapped_count != 2u || result.bound_count != 0u ||
            result.rollback_count != 2u ||
            result.rollback_failure_count != 0u ||
            result.mapped_after_return_count != 0u ||
            result.images[1].rolled_back == 0u ||
            result.images[3].rolled_back == 0u ||
            !expect_events(&context, "VVVVMMMUU",
                expected_indices, 9u))
            return 3;
    }

    {
        static const uint32_t expected_indices[] = {
            0u, 1u, 2u, 3u,
            3u, 1u, 2u, 0u,
            3u, 1u, 2u,
            0u, 2u, 1u, 3u
        };
        reset_context(&context);
        context.fail_bind = 2u;
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_BIND_FAILED ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_BIND ||
            result.failed_image_index != 2u ||
            result.mapped_count != 4u || result.bound_count != 2u ||
            result.rollback_count != 4u ||
            result.mapped_after_return_count != 0u ||
            !expect_events(&context, "VVVVMMMMBBBUUUU",
                expected_indices, 15u))
            return 4;
    }

    {
        static const uint32_t expected_indices[] = {
            0u, 1u, 2u, 3u, 3u, 1u, 2u, 1u, 3u
        };
        reset_context(&context);
        context.fail_map = 2u;
        context.fail_unmap = 1u;
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_ROLLBACK_FAILED ||
            result.cause_status != XB_MACHO_RUNTIME_MAP_FAILED ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_ROLLBACK ||
            result.failed_image_index != 2u ||
            result.rollback_failed_image_index != 1u ||
            result.rollback_failure_count != 1u ||
            result.mapped_after_return_count != 1u ||
            result.images[1].mapped == 0u ||
            result.images[1].image_handle != (void *)&context.tokens[1] ||
            result.images[3].rolled_back == 0u ||
            !expect_events(&context, "VVVVMMMUU",
                expected_indices, 9u))
            return 5;
    }

    {
        static const uint32_t expected_indices[] = {
            0u, 1u, 2u, 3u, 3u, 1u, 2u, 2u, 1u, 3u
        };
        reset_context(&context);
        context.fail_map = 2u;
        context.partial_map = 2u;
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_MAP_FAILED ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_MAP ||
            result.failed_image_index != 2u ||
            result.mapped_count != 2u || result.partial_map_count != 1u ||
            result.bound_count != 0u || result.rollback_count != 3u ||
            result.rollback_failure_count != 0u ||
            result.mapped_after_return_count != 0u ||
            result.images[2].mapped != 0u ||
            result.images[2].partially_mapped != 0u ||
            result.images[2].rolled_back == 0u ||
            result.images[1].rolled_back == 0u ||
            result.images[3].rolled_back == 0u ||
            !expect_events(&context, "VVVVMMMUUU",
                expected_indices, 10u))
            return 10;
    }

    {
        static const uint32_t expected_indices[] = {
            0u, 1u, 2u, 3u, 3u, 1u, 2u, 2u, 1u, 3u
        };
        reset_context(&context);
        context.fail_map = 2u;
        context.partial_map = 2u;
        context.unexpected_partial_outcome = 1;
        context.fail_unmap = 2u;
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_ROLLBACK_FAILED ||
            result.cause_status != XB_MACHO_RUNTIME_MAP_FAILED ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_ROLLBACK ||
            result.failed_image_index != 2u ||
            result.rollback_failed_image_index != 2u ||
            result.partial_map_count != 1u ||
            result.rollback_count != 3u ||
            result.rollback_failure_count != 1u ||
            result.mapped_after_return_count != 1u ||
            result.images[2].mapped == 0u ||
            result.images[2].partially_mapped == 0u ||
            result.images[2].rolled_back != 0u ||
            result.images[2].image_handle != (void *)&context.tokens[2] ||
            result.images[1].rolled_back == 0u ||
            result.images[3].rolled_back == 0u ||
            !expect_events(&context, "VVVVMMMUUU",
                expected_indices, 10u))
            return 11;
    }

    {
        const xb_dyld_graph_edge cycle[2] = { { 0u, 1u }, { 1u, 0u } };
        reset_context(&context);
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, cycle, 2u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_DEPENDENCY_GRAPH_ERROR ||
            result.failure_stage != XB_MACHO_RUNTIME_STAGE_GRAPH ||
            result.order_count != 0u || result.validated_count != 0u ||
            context.event_count != 0u)
            return 6;
    }

    {
        xb_macho_runtime_image_spec duplicate[TOKEN_COUNT];
        memcpy(duplicate, images, sizeof(duplicate));
        duplicate[3].install_name = duplicate[0].install_name;
        reset_context(&context);
        status = xb_macho_run_load_transaction(duplicate, TOKEN_COUNT, edges,
            4u, &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_MALFORMED ||
            context.event_count != 0u)
            return 7;
    }

    {
        reset_context(&context);
        status = xb_macho_run_load_transaction(images, TOKEN_COUNT, edges, 4u,
            NULL, &context, &result);
        if (status != XB_MACHO_RUNTIME_INVALID_ARGUMENT ||
            result.status != XB_MACHO_RUNTIME_INVALID_ARGUMENT)
            return 8;
    }

    {
        xb_macho_runtime_image_spec empty[TOKEN_COUNT];
        memcpy(empty, images, sizeof(empty));
        empty[2].install_name = "";
        reset_context(&context);
        status = xb_macho_run_load_transaction(empty, TOKEN_COUNT, edges, 4u,
            &operations, &context, &result);
        if (status != XB_MACHO_RUNTIME_MALFORMED ||
            context.event_count != 0u)
            return 9;
    }

    puts("XB9_59_PARTIAL_MAP_ROLLBACK_OK");
    return 0;
}
