#include "objc_runtime_registration_plan.h"

#include <stdlib.h>
#include <string.h>

#define XB9_OBJC_CLASS_POINTER_SIZE 8u

static void xb9_objc_set_diagnostic(
    xb9_objc_registration_diagnostic *diagnostic,
    xb9_objc_registration_status status,
    size_t image_index,
    size_t class_index,
    size_t method_index,
    xb9_objc_class_graph_status graph_status) {
    if (diagnostic == NULL) return;
    memset(diagnostic, 0, sizeof(*diagnostic));
    diagnostic->status = status;
    diagnostic->image_index = image_index;
    diagnostic->class_index = class_index;
    diagnostic->method_index = method_index;
    diagnostic->graph_status = graph_status;
}

static int xb9_objc_valid_string(
    const char *value, size_t capacity, size_t *out_length) {
    const char *end;
    if (value == NULL || out_length == NULL) return 0;
    end = (const char *)memchr(value, '\0', capacity);
    if (end == NULL) return 0;
    *out_length = (size_t)(end - value);
    return *out_length != 0u;
}

static int xb9_objc_ranges_overlap(
    const void *left, size_t left_size,
    const void *right, size_t right_size) {
    uintptr_t left_start, right_start;
    if (left_size == 0u || right_size == 0u) return 0;
    if (left == NULL || right == NULL) return 1;
    left_start = (uintptr_t)left;
    right_start = (uintptr_t)right;
    if (left_size > UINTPTR_MAX - left_start ||
        right_size > UINTPTR_MAX - right_start)
        return 1;
    return left_start < right_start + right_size &&
           right_start < left_start + left_size;
}

static const xb_macho_runtime_dependency_mapping_image *
xb9_objc_find_dylib_mapping(
    const xb_macho_runtime_application_result *application,
    uint32_t discovery_index,
    size_t *out_mapping_index) {
    size_t i;
    for (i = 0u; i < application->dylibs.image_count; ++i) {
        if (application->dylibs.images[i].discovery_image_index ==
            discovery_index) {
            if (out_mapping_index != NULL) *out_mapping_index = i;
            return &application->dylibs.images[i];
        }
    }
    return NULL;
}

static int xb9_objc_application_is_ready(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_application_result *application) {
    size_t expected_dylib_count, i;
    if (discovery == NULL || application == NULL ||
        discovery->image_count == 0u ||
        discovery->image_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES ||
        discovery->images[0].is_root == 0u ||
        application->root_image.allocation == NULL ||
        application->root_image.allocation_size == 0u ||
        application->root_file_bytes == NULL ||
        application->root_file_size == 0u ||
        application->root_image.segment_count == 0u ||
        application->root_image.segment_count > XB_MACHO_MAX_SEGMENTS ||
        application->root_image.dependency_count !=
            discovery->images[0].dependency_count)
        return 0;

    if (application->root_image.chained_bind_count != 0u &&
        application->root_image.chained_binds_applied == 0)
        return 0;

    expected_dylib_count = discovery->image_count - 1u;
    if (application->dylibs.image_count != expected_dylib_count ||
        application->dylibs.transaction.image_count != expected_dylib_count ||
        application->dylibs.transaction.status != XB_MACHO_RUNTIME_OK ||
        application->dylibs.transaction.bound_count != expected_dylib_count)
        return 0;

    for (i = 0u; i < expected_dylib_count; ++i) {
        const xb_macho_runtime_dependency_mapping_image *mapping =
            &application->dylibs.images[i];
        const xb_macho_dylib_runtime_image *runtime_image =
            &mapping->runtime_image;
        const xb_macho_runtime_image_result *transaction_image =
            &application->dylibs.transaction.images[i];
        uint32_t discovery_index = mapping->discovery_image_index;

        if (discovery_index == 0u ||
            (size_t)discovery_index >= discovery->image_count ||
            mapping->discovery_image_index != (uint32_t)(i + 1u) ||
            runtime_image->file_bytes == NULL ||
            runtime_image->file_size == 0u ||
            runtime_image->mapped_image.allocation == NULL ||
            runtime_image->mapped_image.segment_count == 0u ||
            runtime_image->mapped_image.segment_count >
                XB_MACHO_DYLIB_MAX_SEGMENTS ||
            transaction_image->mapped == 0u ||
            transaction_image->bound == 0u ||
            transaction_image->last_lifecycle_state != XB_IMAGE_BOUND ||
            transaction_image->image_handle !=
                &application->dylibs.images[i].runtime_image.mapped_image)
            return 0;

        if (strcmp(runtime_image->mapped_image.install_name,
                   discovery->images[discovery_index].install_name) != 0 ||
            strcmp(runtime_image->validated_plan.install_name,
                   discovery->images[discovery_index].install_name) != 0 ||
            runtime_image->validated_plan.dependency_count !=
                discovery->images[discovery_index].dependency_count ||
            runtime_image->file_size !=
                (size_t)discovery->images[discovery_index].selected_slice_size)
            return 0;

        if (runtime_image->validated_plan.chained_bind_count != 0u &&
            runtime_image->chained_binds_applied == 0)
            return 0;
    }
    return 1;
}

/* Returns a host address only when the entire range lies in one segment
 * whose declared initial protection includes every required bit. */
static int xb9_objc_map_range(
    const xb_macho_runtime_application_result *application,
    size_t image_index,
    uint64_t guest_address,
    size_t range_size,
    int32_t required_protection,
    uintptr_t *out_host_address) {
    size_t segment_index;
    void *translated = NULL;
    int matched = 0;

    if (application == NULL || out_host_address == NULL ||
        range_size == 0u || image_index >= XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES)
        return 0;

    if (image_index == 0u) {
        const xb_macho_loaded_image *image = &application->root_image;
        if (image->allocation == NULL ||
            guest_address < image->minimum_vm_address)
            return 0;
        for (segment_index = 0u;
             segment_index < image->segment_count; ++segment_index) {
            const xb_macho_loaded_segment *segment =
                &image->segments[segment_index];
            uint64_t delta;
            if (guest_address < segment->vm_address ||
                (segment->initial_protection & required_protection) !=
                    required_protection)
                continue;
            delta = guest_address - segment->vm_address;
            if (delta > segment->vm_size ||
                (uint64_t)range_size > segment->vm_size - delta)
                continue;
            matched = 1;
            break;
        }
        if (!matched) return 0;
        {
            uint64_t allocation_offset =
                guest_address - image->minimum_vm_address;
            if (allocation_offset > (uint64_t)SIZE_MAX ||
                allocation_offset > (uint64_t)image->allocation_size ||
                (uint64_t)range_size >
                    (uint64_t)image->allocation_size - allocation_offset)
                return 0;
            translated = (uint8_t *)image->allocation +
                         (size_t)allocation_offset;
        }
    } else {
        const xb_macho_runtime_dependency_mapping_image *mapping =
            xb9_objc_find_dylib_mapping(
                application, (uint32_t)image_index, NULL);
        const xb_macho_mapped_dylib *image;
        if (mapping == NULL) return 0;
        image = &mapping->runtime_image.mapped_image;
        if (image->allocation == NULL ||
            guest_address < image->minimum_vm_address)
            return 0;
        for (segment_index = 0u;
             segment_index < image->segment_count; ++segment_index) {
            const xb_macho_dylib_segment *segment =
                &image->segments[segment_index];
            uint64_t delta;
            if (guest_address < segment->vm_address ||
                (segment->initial_protection & required_protection) !=
                    required_protection)
                continue;
            delta = guest_address - segment->vm_address;
            if (delta > segment->vm_size ||
                (uint64_t)range_size > segment->vm_size - delta)
                continue;
            matched = 1;
            break;
        }
        if (!matched) return 0;
        {
            uint64_t allocation_offset =
                guest_address - image->minimum_vm_address;
            if (allocation_offset > (uint64_t)SIZE_MAX ||
                allocation_offset > (uint64_t)image->allocation_size ||
                (uint64_t)range_size >
                    (uint64_t)image->allocation_size - allocation_offset)
                return 0;
            translated = (uint8_t *)image->allocation +
                         (size_t)allocation_offset;
        }
    }

    if ((uintptr_t)translated > UINTPTR_MAX - range_size)
        return 0;
    *out_host_address = (uintptr_t)translated;
    return 1;
}

static xb9_objc_registration_status xb9_objc_validate_metadata_views(
    const xb_macho_runtime_discovery_result *discovery,
    const xb9_objc_metadata_image_view *metadata_images,
    size_t metadata_image_count,
    size_t *out_class_count,
    size_t *out_method_count) {
    size_t image_index, total_classes = 0u, total_methods = 0u;

    if (discovery == NULL || metadata_images == NULL ||
        metadata_image_count != discovery->image_count ||
        metadata_image_count == 0u ||
        metadata_image_count > XB9_OBJC_CLASS_GRAPH_MAX_IMAGES)
        return XB9_OBJC_REGISTRATION_MALFORMED_DISCOVERY;

    for (image_index = 0u; image_index < metadata_image_count; ++image_index) {
        const xb9_objc_metadata_image_view *view =
            &metadata_images[image_index];
        const xb_macho_runtime_discovered_image *discovered =
            &discovery->images[image_index];
        size_t dependency_index, ignored;

        if ((view->class_count != 0u && view->classes == NULL) ||
            (view->method_count != 0u && view->methods == NULL) ||
            (view->dependency_count != 0u &&
             view->dependency_install_names == NULL) ||
            view->dependency_count != discovered->dependency_count)
            return XB9_OBJC_REGISTRATION_METADATA_MISMATCH;

        if (image_index == 0u) {
            if (discovered->is_root == 0u)
                return XB9_OBJC_REGISTRATION_MALFORMED_DISCOVERY;
        } else {
            if (discovered->is_root != 0u ||
                !xb9_objc_valid_string(
                    discovered->install_name,
                    sizeof(discovered->install_name), &ignored) ||
                view->install_name == NULL ||
                !xb9_objc_valid_string(
                    view->install_name, XB9_OBJC_CLASS_GRAPH_NAME_LIMIT,
                    &ignored) ||
                strcmp(view->install_name, discovered->install_name) != 0)
                return XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
        }

        for (dependency_index = 0u;
             dependency_index < view->dependency_count;
             ++dependency_index) {
            const char *actual = view->dependency_install_names[dependency_index];
            const char *expected =
                discovered->dependencies[dependency_index].install_name;
            if (!xb9_objc_valid_string(
                    actual, XB9_OBJC_CLASS_GRAPH_NAME_LIMIT, &ignored) ||
                !xb9_objc_valid_string(
                    expected, sizeof(discovered->dependencies[dependency_index].install_name),
                    &ignored) || strcmp(actual, expected) != 0)
                return XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
        }

        if (view->class_count >
            XB9_OBJC_REGISTRATION_MAX_CLASSES - total_classes ||
            view->method_count >
            XB9_OBJC_REGISTRATION_MAX_METHODS - total_methods)
            return XB9_OBJC_REGISTRATION_CAPACITY_EXCEEDED;
        total_classes += view->class_count;
        total_methods += view->method_count;
    }

    if (total_classes == 0u)
        return XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
    *out_class_count = total_classes;
    *out_method_count = total_methods;
    return XB9_OBJC_REGISTRATION_OK;
}

static int xb9_objc_copy_name(
    char destination[XB9_OBJC_METADATA_NAME_CAPACITY],
    const char source[XB9_OBJC_METADATA_NAME_CAPACITY]) {
    size_t length;
    if (!xb9_objc_valid_string(
            source, XB9_OBJC_METADATA_NAME_CAPACITY, &length))
        return 0;
    memcpy(destination, source, length + 1u);
    if (length + 1u < XB9_OBJC_METADATA_NAME_CAPACITY)
        memset(destination + length + 1u, 0,
               XB9_OBJC_METADATA_NAME_CAPACITY - length - 1u);
    return 1;
}

static xb9_objc_registration_status xb9_objc_validate_unique_class_names(
    const xb9_objc_metadata_image_view *images,
    size_t image_count,
    size_t *out_bad_image,
    size_t *out_bad_class) {
    size_t image_index, class_index, prior_image, prior_class;
    for (image_index = 0u; image_index < image_count; ++image_index) {
        for (class_index = 0u;
             class_index < images[image_index].class_count;
             ++class_index) {
            const char *name = images[image_index].classes[class_index].name;
            size_t name_length;
            if (!xb9_objc_valid_string(
                    name, XB9_OBJC_METADATA_NAME_CAPACITY, &name_length)) {
                *out_bad_image = image_index;
                *out_bad_class = class_index;
                return XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
            }
            for (prior_image = 0u; prior_image <= image_index; ++prior_image) {
                size_t limit = prior_image == image_index
                    ? class_index : images[prior_image].class_count;
                for (prior_class = 0u; prior_class < limit; ++prior_class) {
                    if (strcmp(
                            images[prior_image].classes[prior_class].name,
                            name) == 0) {
                        *out_bad_image = image_index;
                        *out_bad_class = class_index;
                        return XB9_OBJC_REGISTRATION_DUPLICATE_CLASS;
                    }
                }
            }
        }
    }
    return XB9_OBJC_REGISTRATION_OK;
}

xb9_objc_registration_status xb9_objc_runtime_registration_plan_build(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_application_result *application,
    const xb9_objc_metadata_image_view *metadata_images,
    size_t metadata_image_count,
    xb9_objc_runtime_class_candidate *out_classes,
    size_t class_capacity,
    size_t *out_class_count,
    xb9_objc_runtime_method_candidate *out_methods,
    size_t method_capacity,
    size_t *out_method_count,
    xb9_objc_registration_diagnostic *diagnostic) {
    xb9_objc_runtime_class_candidate *staged_classes = NULL;
    xb9_objc_runtime_method_candidate *staged_methods = NULL;
    xb9_objc_class_graph_node *graph_nodes = NULL;
    size_t class_count = 0u, method_count = 0u;
    size_t image_method_bases[XB9_OBJC_CLASS_GRAPH_MAX_IMAGES];
    size_t image_index, class_index, method_index, flat_class = 0u;
    xb9_objc_registration_status status;
    xb9_objc_class_graph_status graph_status;

    xb9_objc_set_diagnostic(
        diagnostic, XB9_OBJC_REGISTRATION_INVALID_ARGUMENT,
        SIZE_MAX, SIZE_MAX, SIZE_MAX, XB9_OBJC_CLASS_GRAPH_OK);

    if (out_class_count == NULL || out_method_count == NULL)
        return XB9_OBJC_REGISTRATION_INVALID_ARGUMENT;
    *out_class_count = 0u;
    *out_method_count = 0u;
    if ((class_capacity != 0u && out_classes == NULL) ||
        (method_capacity != 0u && out_methods == NULL) ||
        (discovery == NULL) || (application == NULL) ||
        (metadata_images == NULL) ||
        class_capacity > XB9_OBJC_REGISTRATION_MAX_CLASSES ||
        method_capacity > XB9_OBJC_REGISTRATION_MAX_METHODS)
        return XB9_OBJC_REGISTRATION_INVALID_ARGUMENT;

    if (!xb9_objc_application_is_ready(discovery, application)) {
        status = XB9_OBJC_REGISTRATION_APPLICATION_NOT_READY;
        goto fail;
    }

    status = xb9_objc_validate_metadata_views(
        discovery, metadata_images, metadata_image_count,
        &class_count, &method_count);
    if (status != XB9_OBJC_REGISTRATION_OK) goto fail;
    if (class_count > class_capacity || method_count > method_capacity) {
        status = XB9_OBJC_REGISTRATION_CAPACITY_EXCEEDED;
        goto fail;
    }
    if (xb9_objc_ranges_overlap(
            out_classes, class_count * sizeof(*out_classes),
            out_methods, method_count * sizeof(*out_methods))) {
        status = XB9_OBJC_REGISTRATION_INVALID_ARGUMENT;
        goto fail;
    }

    {
        size_t bad_image = SIZE_MAX, bad_class = SIZE_MAX;
        status = xb9_objc_validate_unique_class_names(
            metadata_images, metadata_image_count,
            &bad_image, &bad_class);
        if (status != XB9_OBJC_REGISTRATION_OK) {
            xb9_objc_set_diagnostic(
                diagnostic, status, bad_image, bad_class, SIZE_MAX,
                XB9_OBJC_CLASS_GRAPH_OK);
            goto fail;
        }
    }

    staged_classes = (xb9_objc_runtime_class_candidate *)calloc(
        class_count, sizeof(*staged_classes));
    if (method_count != 0u) {
        staged_methods = (xb9_objc_runtime_method_candidate *)calloc(
            method_count, sizeof(*staged_methods));
    }
    graph_nodes = (xb9_objc_class_graph_node *)calloc(
        class_count, sizeof(*graph_nodes));
    if (staged_classes == NULL ||
        (method_count != 0u && staged_methods == NULL) ||
        graph_nodes == NULL) {
        status = XB9_OBJC_REGISTRATION_ALLOCATION_FAILED;
        goto fail;
    }

    flat_class = 0u;
    method_index = 0u;
    for (image_index = 0u;
         image_index < metadata_image_count;
         ++image_index) {
        const xb9_objc_metadata_image_view *view =
            &metadata_images[image_index];
        image_method_bases[image_index] = method_index;

        for (class_index = 0u;
             class_index < view->class_count;
             ++class_index, ++flat_class) {
            const xb9_objc_metadata_class *metadata_class =
                &view->classes[class_index];
            xb9_objc_runtime_class_candidate *candidate =
                &staged_classes[flat_class];
            uintptr_t host_class;

            if ((metadata_class->class_vm_address &
                 (XB9_OBJC_CLASS_POINTER_SIZE - 1u)) != 0u ||
                !xb9_objc_map_range(
                    application, image_index,
                    metadata_class->class_vm_address,
                    XB9_OBJC_RUNTIME_CLASS_LAYOUT_SIZE, 1,
                    &host_class) ||
                (host_class & (XB9_OBJC_CLASS_POINTER_SIZE - 1u)) != 0u) {
                xb9_objc_set_diagnostic(
                    diagnostic, XB9_OBJC_REGISTRATION_CLASS_UNMAPPED,
                    image_index, class_index, SIZE_MAX,
                    XB9_OBJC_CLASS_GRAPH_OK);
                status = XB9_OBJC_REGISTRATION_CLASS_UNMAPPED;
                goto fail;
            }

            candidate->image_index = image_index;
            candidate->class_index = class_index;
            candidate->superclass_class_index = SIZE_MAX;
            candidate->class_vm_address = metadata_class->class_vm_address;
            candidate->class_host_address = host_class;
            candidate->superclass_resolution = XB9_OBJC_SUPERCLASS_UNRESOLVED;
            if (!xb9_objc_copy_name(candidate->name, metadata_class->name)) {
                status = XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
                goto fail;
            }
        }

        method_index += view->method_count;
    }

    graph_status = xb9_objc_class_graph_link(
        metadata_images, metadata_image_count,
        graph_nodes, class_count, &flat_class);
    if (graph_status != XB9_OBJC_CLASS_GRAPH_OK ||
        flat_class != class_count) {
        status = XB9_OBJC_REGISTRATION_GRAPH_FAILED;
        xb9_objc_set_diagnostic(
            diagnostic, status, SIZE_MAX, SIZE_MAX, SIZE_MAX, graph_status);
        goto fail;
    }

    /* Resolve and verify the already-fixed superclass slot in each mapped
     * class object. We never write to that slot in this phase. */
    flat_class = 0u;
    for (image_index = 0u;
         image_index < metadata_image_count;
         ++image_index) {
        const xb9_objc_metadata_image_view *view =
            &metadata_images[image_index];
        for (class_index = 0u;
             class_index < view->class_count;
             ++class_index, ++flat_class) {
            const xb9_objc_class_graph_node *node = &graph_nodes[flat_class];
            xb9_objc_runtime_class_candidate *candidate =
                &staged_classes[flat_class];
            uintptr_t expected_superclass = 0u;
            uintptr_t actual_superclass = 0u;

            candidate->superclass_resolution = node->superclass_resolution;
            if (node->superclass_resolution ==
                XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL ||
                node->superclass_resolution ==
                XB9_OBJC_SUPERCLASS_RESOLVED_IMPORTED) {
                if (node->superclass_flat_index >= class_count) {
                    status = XB9_OBJC_REGISTRATION_GRAPH_FAILED;
                    goto fail;
                }
                candidate->superclass_class_index =
                    node->superclass_flat_index;
                expected_superclass =
                    staged_classes[node->superclass_flat_index].class_host_address;
                candidate->superclass_host_address = expected_superclass;
            } else if (node->superclass_resolution ==
                       XB9_OBJC_SUPERCLASS_ROOT) {
                candidate->superclass_class_index = SIZE_MAX;
                candidate->superclass_host_address = 0u;
            } else if (node->superclass_resolution ==
                       XB9_OBJC_SUPERCLASS_AMBIGUOUS) {
                xb9_objc_set_diagnostic(
                    diagnostic, XB9_OBJC_REGISTRATION_SUPERCLASS_AMBIGUOUS,
                    image_index, class_index, SIZE_MAX,
                    XB9_OBJC_CLASS_GRAPH_OK);
                status = XB9_OBJC_REGISTRATION_SUPERCLASS_AMBIGUOUS;
                goto fail;
            } else {
                xb9_objc_set_diagnostic(
                    diagnostic, XB9_OBJC_REGISTRATION_SUPERCLASS_UNRESOLVED,
                    image_index, class_index, SIZE_MAX,
                    XB9_OBJC_CLASS_GRAPH_OK);
                status = XB9_OBJC_REGISTRATION_SUPERCLASS_UNRESOLVED;
                goto fail;
            }

            memcpy(&actual_superclass,
                   (const void *)(candidate->class_host_address +
                       XB9_OBJC_RUNTIME_SUPERCLASS_FIELD_OFFSET),
                   sizeof(actual_superclass));
            if (actual_superclass != expected_superclass) {
                xb9_objc_set_diagnostic(
                    diagnostic,
                    XB9_OBJC_REGISTRATION_SUPERCLASS_POINTER_MISMATCH,
                    image_index, class_index, SIZE_MAX,
                    XB9_OBJC_CLASS_GRAPH_OK);
                status = XB9_OBJC_REGISTRATION_SUPERCLASS_POINTER_MISMATCH;
                goto fail;
            }
        }
    }

    /* Materialize method plans only after every class and superclass passed. */
    flat_class = 0u;
    method_index = 0u;
    for (image_index = 0u;
         image_index < metadata_image_count;
         ++image_index) {
        const xb9_objc_metadata_image_view *view =
            &metadata_images[image_index];
        for (class_index = 0u;
             class_index < view->class_count;
             ++class_index, ++flat_class) {
            const xb9_objc_metadata_class *metadata_class =
                &view->classes[class_index];
            xb9_objc_runtime_class_candidate *class_candidate =
                &staged_classes[flat_class];
            if (metadata_class->first_method > view->method_count ||
                metadata_class->method_count >
                    view->method_count - metadata_class->first_method) {
                status = XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
                goto fail;
            }
            class_candidate->first_method =
                image_method_bases[image_index] +
                metadata_class->first_method;
            class_candidate->method_count = metadata_class->method_count;

            for (method_index = 0u;
                 method_index < metadata_class->method_count;
                 ++method_index) {
                const xb9_objc_metadata_method *metadata_method =
                    &view->methods[metadata_class->first_method + method_index];
                xb9_objc_runtime_method_candidate *method_candidate =
                    &staged_methods[
                        image_method_bases[image_index] +
                        metadata_class->first_method + method_index];
                size_t entry_size;
                uintptr_t host_entry, host_implementation;
                size_t selector_length, encoding_length;

                if (metadata_method->relative_entry > 1u ||
                    metadata_method->implementation_vm_address == 0u ||
                    !xb9_objc_valid_string(
                        metadata_method->selector,
                        XB9_OBJC_METADATA_NAME_CAPACITY,
                        &selector_length) ||
                    !xb9_objc_valid_string(
                        metadata_method->type_encoding,
                        XB9_OBJC_METADATA_NAME_CAPACITY,
                        &encoding_length)) {
                    xb9_objc_set_diagnostic(
                        diagnostic, XB9_OBJC_REGISTRATION_METADATA_MISMATCH,
                        image_index, class_index, method_index,
                        XB9_OBJC_CLASS_GRAPH_OK);
                    status = XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
                    goto fail;
                }

                if (!xb9_objc_map_range(
                        application, image_index,
                        metadata_method->selector_vm_address,
                        selector_length + 1u, 1,
                        &method_candidate->selector_host_address)) {
                    xb9_objc_set_diagnostic(
                        diagnostic,
                        XB9_OBJC_REGISTRATION_METADATA_MISMATCH,
                        image_index, class_index, method_index,
                        XB9_OBJC_CLASS_GRAPH_OK);
                    status = XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
                    goto fail;
                }
                if (memcmp(
                        (const void *)method_candidate->selector_host_address,
                        metadata_method->selector,
                        selector_length + 1u) != 0) {
                    status = XB9_OBJC_REGISTRATION_METADATA_MISMATCH;
                    goto fail;
                }

                entry_size = metadata_method->relative_entry != 0u ? 12u : 24u;
                if ((metadata_method->relative_entry != 0u &&
                     (metadata_method->entry_vm_address & 3u) != 0u) ||
                    (metadata_method->relative_entry == 0u &&
                     (metadata_method->entry_vm_address & 7u) != 0u) ||
                    !xb9_objc_map_range(
                        application, image_index,
                        metadata_method->entry_vm_address,
                        entry_size, 1, &host_entry)) {
                    xb9_objc_set_diagnostic(
                        diagnostic,
                        XB9_OBJC_REGISTRATION_METHOD_ENTRY_UNMAPPED,
                        image_index, class_index, method_index,
                        XB9_OBJC_CLASS_GRAPH_OK);
                    status = XB9_OBJC_REGISTRATION_METHOD_ENTRY_UNMAPPED;
                    goto fail;
                }

                if (!xb9_objc_map_range(
                        application, image_index,
                        metadata_method->implementation_vm_address,
                        1u, 4, &host_implementation)) {
                    xb9_objc_set_diagnostic(
                        diagnostic,
                        XB9_OBJC_REGISTRATION_IMPLEMENTATION_NOT_EXECUTABLE,
                        image_index, class_index, method_index,
                        XB9_OBJC_CLASS_GRAPH_OK);
                    status =
                        XB9_OBJC_REGISTRATION_IMPLEMENTATION_NOT_EXECUTABLE;
                    goto fail;
                }

                method_candidate->image_index = image_index;
                method_candidate->class_index = class_index;
                method_candidate->selector_vm_address =
                    metadata_method->selector_vm_address;
                method_candidate->entry_vm_address =
                    metadata_method->entry_vm_address;
                method_candidate->implementation_vm_address =
                    metadata_method->implementation_vm_address;
                method_candidate->entry_host_address = host_entry;
                method_candidate->implementation_host_address =
                    host_implementation;
                method_candidate->relative_entry =
                    metadata_method->relative_entry;
                memcpy(method_candidate->selector,
                       metadata_method->selector, selector_length + 1u);
                memcpy(method_candidate->type_encoding,
                       metadata_method->type_encoding, encoding_length + 1u);
            }
        }
    }

    if (class_count != 0u)
        memcpy(out_classes, staged_classes,
               class_count * sizeof(*staged_classes));
    if (method_count != 0u)
        memcpy(out_methods, staged_methods,
               method_count * sizeof(*staged_methods));
    *out_class_count = class_count;
    *out_method_count = method_count;
    xb9_objc_set_diagnostic(
        diagnostic, XB9_OBJC_REGISTRATION_OK,
        SIZE_MAX, SIZE_MAX, SIZE_MAX, XB9_OBJC_CLASS_GRAPH_OK);
    status = XB9_OBJC_REGISTRATION_OK;

fail:
    free(staged_classes);
    free(staged_methods);
    free(graph_nodes);
    if (status != XB9_OBJC_REGISTRATION_OK) {
        *out_class_count = 0u;
        *out_method_count = 0u;
        if (diagnostic == NULL ||
            diagnostic->status == XB9_OBJC_REGISTRATION_INVALID_ARGUMENT)
            xb9_objc_set_diagnostic(
                diagnostic, status, SIZE_MAX, SIZE_MAX, SIZE_MAX,
                XB9_OBJC_CLASS_GRAPH_OK);
    }
    return status;
}

const char *xb9_objc_registration_status_name(
    xb9_objc_registration_status status) {
    switch (status) {
    case XB9_OBJC_REGISTRATION_OK: return "ok";
    case XB9_OBJC_REGISTRATION_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_OBJC_REGISTRATION_APPLICATION_NOT_READY:
        return "application_not_ready";
    case XB9_OBJC_REGISTRATION_MALFORMED_DISCOVERY:
        return "malformed_discovery";
    case XB9_OBJC_REGISTRATION_METADATA_MISMATCH:
        return "metadata_mismatch";
    case XB9_OBJC_REGISTRATION_DUPLICATE_CLASS: return "duplicate_class";
    case XB9_OBJC_REGISTRATION_CAPACITY_EXCEEDED:
        return "capacity_exceeded";
    case XB9_OBJC_REGISTRATION_ALLOCATION_FAILED: return "allocation_failed";
    case XB9_OBJC_REGISTRATION_CLASS_UNMAPPED: return "class_unmapped";
    case XB9_OBJC_REGISTRATION_METHOD_ENTRY_UNMAPPED:
        return "method_entry_unmapped";
    case XB9_OBJC_REGISTRATION_IMPLEMENTATION_NOT_EXECUTABLE:
        return "implementation_not_executable";
    case XB9_OBJC_REGISTRATION_SUPERCLASS_UNRESOLVED:
        return "superclass_unresolved";
    case XB9_OBJC_REGISTRATION_SUPERCLASS_AMBIGUOUS:
        return "superclass_ambiguous";
    case XB9_OBJC_REGISTRATION_SUPERCLASS_POINTER_MISMATCH:
        return "superclass_pointer_mismatch";
    case XB9_OBJC_REGISTRATION_GRAPH_FAILED: return "graph_failed";
    default: return "unknown";
    }
}
