#include "objc_class_graph.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define XB9_OBJC_CLASS_SYMBOL_PREFIX "_OBJC_CLASS_$_"
static int bounded_string(const char *value, size_t capacity, size_t *length) {
    const char *end;
    if (value == NULL || length == NULL) return 0;
    end = (const char *)memchr(value, '\0', capacity);
    if (end == NULL) return 0;
    *length = (size_t)(end - value);
    return *length != 0u;
}
static int string_equal(const char *left, const char *right) {
    return left != NULL && right != NULL && strcmp(left, right) == 0;
}
static xb9_objc_class_graph_status validate_images(
    const xb9_objc_metadata_image_view *images, size_t image_count,
    size_t *total_out) {
    size_t i, total = 0u;
    if ((image_count != 0u && images == NULL) ||
        image_count > XB9_OBJC_CLASS_GRAPH_MAX_IMAGES || total_out == NULL)
        return XB9_OBJC_CLASS_GRAPH_INVALID_ARGUMENT;
    for (i = 0u; i < image_count; ++i) {
        const xb9_objc_metadata_image_view *image = &images[i];
        size_t j, ignored;
        if ((image->class_count != 0u && image->classes == NULL) ||
            (image->method_count != 0u && image->methods == NULL) ||
            (image->dependency_count != 0u &&
             image->dependency_install_names == NULL))
            return XB9_OBJC_CLASS_GRAPH_INVALID_ARGUMENT;
        if (image->install_name != NULL &&
            !bounded_string(image->install_name,
                            XB9_OBJC_CLASS_GRAPH_NAME_LIMIT, &ignored))
            return XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA;
        for (j = 0u; j < image->dependency_count; ++j) {
            if (!bounded_string(image->dependency_install_names[j],
                                XB9_OBJC_CLASS_GRAPH_NAME_LIMIT, &ignored))
                return XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA;
        }
        if (image->class_count > XB9_OBJC_CLASS_GRAPH_MAX_CLASSES - total)
            return XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED;
        total += image->class_count;
        for (j = 0u; j < image->class_count; ++j) {
            const xb9_objc_metadata_class *record = &image->classes[j];
            size_t name_length;
            if (!bounded_string(record->name,
                                XB9_OBJC_METADATA_NAME_CAPACITY,
                                &name_length) ||
                record->first_method > image->method_count ||
                record->method_count >
                    image->method_count - record->first_method ||
                record->superclass_is_bound > 1u)
                return XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA;
            if (record->superclass_is_bound != 0u) {
                size_t symbol_length;
                const size_t prefix_length =
                    sizeof(XB9_OBJC_CLASS_SYMBOL_PREFIX) - 1u;
                if (record->superclass_vm_address != 0u ||
                    record->superclass_library_ordinal < 0 ||
                    !bounded_string(record->superclass_import_symbol,
                                    XB9_OBJC_METADATA_NAME_CAPACITY,
                                    &symbol_length) ||
                    symbol_length <= prefix_length ||
                    memcmp(record->superclass_import_symbol,
                           XB9_OBJC_CLASS_SYMBOL_PREFIX,
                           prefix_length) != 0)
                    return XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA;
            }
        }
    }
    *total_out = total;
    return XB9_OBJC_CLASS_GRAPH_OK;
}
static size_t find_image_by_install_name(
    const xb9_objc_metadata_image_view *images, size_t image_count,
    const char *install_name, size_t *match_count) {
    size_t i, match = SIZE_MAX, count = 0u;
    for (i = 0u; i < image_count; ++i) {
        if (string_equal(images[i].install_name, install_name)) {
            match = i;
            ++count;
        }
    }
    *match_count = count;
    return match;
}
static size_t find_class_by_name(
    const xb9_objc_metadata_image_view *image,
    const char *class_name, size_t *match_count) {
    size_t i, match = SIZE_MAX, count = 0u;
    for (i = 0u; i < image->class_count; ++i) {
        if (strcmp(image->classes[i].name, class_name) == 0) {
            match = i;
            ++count;
        }
    }
    *match_count = count;
    return match;
}
static xb9_objc_class_graph_status resolve_parent(
    const xb9_objc_metadata_image_view *images, size_t image_count,
    size_t image_index, size_t class_index,
    const size_t *image_bases,
    xb9_objc_class_graph_node *node, size_t *parent_flat_index) {
    const xb9_objc_metadata_image_view *image = &images[image_index];
    const xb9_objc_metadata_class *record = &image->classes[class_index];
    size_t target_image = image_index, target_class, matches, i;
    const char *target_name;
    int imported = 0;
    *parent_flat_index = SIZE_MAX;
    printf("XB9_120_PARENT_INIT class=%zu value=%llu\\n", class_index,
           (unsigned long long)*parent_flat_index); fflush(stdout);
    node->image_index = image_index;
    node->class_index = class_index;
    node->superclass_image_index = SIZE_MAX;
    node->superclass_class_index = SIZE_MAX;
    if (record->superclass_is_bound == 0u) {
        if (record->superclass_vm_address == 0u) {
            node->superclass_resolution = XB9_OBJC_SUPERCLASS_ROOT;
            return XB9_OBJC_CLASS_GRAPH_OK;
        }
        target_class = SIZE_MAX;
        matches = 0u;
        for (i = 0u; i < image->class_count; ++i) {
            if (image->classes[i].class_vm_address ==
                record->superclass_vm_address) {
                target_class = i;
                ++matches;
            }
        }
        if (matches == 0u) {
            node->superclass_resolution = XB9_OBJC_SUPERCLASS_UNRESOLVED;
            return XB9_OBJC_CLASS_GRAPH_OK;
        }
        if (matches > 1u) {
            node->superclass_resolution = XB9_OBJC_SUPERCLASS_AMBIGUOUS;
            return XB9_OBJC_CLASS_GRAPH_OK;
        }
        node->superclass_resolution = XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL;
    } else {
        int32_t ordinal = record->superclass_library_ordinal;
        const size_t prefix_length = sizeof(XB9_OBJC_CLASS_SYMBOL_PREFIX) - 1u;
        target_name = record->superclass_import_symbol + prefix_length;
        if (ordinal == 0) {
            target_image = image_index;
        } else {
            const char *dependency_name;
            if ((size_t)ordinal > image->dependency_count ||
                image->dependency_install_names == NULL) {
                node->superclass_resolution = XB9_OBJC_SUPERCLASS_UNRESOLVED;
                return XB9_OBJC_CLASS_GRAPH_OK;
            }
            dependency_name =
                image->dependency_install_names[(size_t)ordinal - 1u];
            target_image = find_image_by_install_name(
                images, image_count, dependency_name, &matches);
            if (matches == 0u) {
                node->superclass_resolution = XB9_OBJC_SUPERCLASS_UNRESOLVED;
                return XB9_OBJC_CLASS_GRAPH_OK;
            }
            if (matches > 1u) {
                node->superclass_resolution = XB9_OBJC_SUPERCLASS_AMBIGUOUS;
                return XB9_OBJC_CLASS_GRAPH_OK;
            }
            imported = 1;
        }
        target_class = find_class_by_name(
            &images[target_image], target_name, &matches);
        if (matches == 0u) {
            node->superclass_resolution = XB9_OBJC_SUPERCLASS_UNRESOLVED;
            return XB9_OBJC_CLASS_GRAPH_OK;
        }
        if (matches > 1u) {
            node->superclass_resolution = XB9_OBJC_SUPERCLASS_AMBIGUOUS;
            return XB9_OBJC_CLASS_GRAPH_OK;
        }
        node->superclass_resolution = imported
            ? XB9_OBJC_SUPERCLASS_RESOLVED_IMPORTED
            : XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL;
    }
    node->superclass_image_index = target_image;
    node->superclass_class_index = target_class;
    if (target_image >= image_count ||
        image_bases[target_image] > SIZE_MAX - target_class)
        return XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA;
    *parent_flat_index = image_bases[target_image] + target_class;
    printf("XB9_120_PARENT_SET class=%zu target=%zu value=%llu\\n",
           class_index, target_class,
           (unsigned long long)*parent_flat_index); fflush(stdout);
    return XB9_OBJC_CLASS_GRAPH_OK;
}
static int graph_has_cycle(
    const size_t *parents, size_t count, uint8_t *colors) {
    size_t start;
    memset(colors, 0, count * sizeof(*colors));
    for (start = 0u; start < count; ++start) {
        size_t cursor = start;
        while (cursor != SIZE_MAX) {
            if (cursor >= count)
                return -1;
            if (colors[cursor] == 1u)
                return 1;
            if (colors[cursor] == 2u)
                break;
            colors[cursor] = 1u;
            cursor = parents[cursor];
        }
        cursor = start;
        while (cursor != SIZE_MAX && cursor < count &&
               colors[cursor] == 1u) {
            size_t next_cursor = parents[cursor];
            colors[cursor] = 2u;
            cursor = next_cursor;
        }
    }
    return 0;
}

xb9_objc_class_graph_status xb9_objc_class_graph_link(
    const xb9_objc_metadata_image_view *images, size_t image_count,
    xb9_objc_class_graph_node *out_nodes, size_t node_capacity,
    size_t *out_node_count) {
    size_t image_bases[XB9_OBJC_CLASS_GRAPH_MAX_IMAGES];
    xb9_objc_class_graph_node *staged = NULL;
    size_t *parents = NULL;
    uint8_t *colors = NULL;
    size_t total = 0u, i, cursor = 0u;
    xb9_objc_class_graph_status status;
    if (out_node_count == NULL)
        return XB9_OBJC_CLASS_GRAPH_INVALID_ARGUMENT;
    *out_node_count = 0u;
    if (node_capacity != 0u && out_nodes == NULL)
        return XB9_OBJC_CLASS_GRAPH_INVALID_ARGUMENT;
    puts("XB9_120_GRAPH_VALIDATE_BEGIN"); fflush(stdout);
    status = validate_images(images, image_count, &total);
    if (status != XB9_OBJC_CLASS_GRAPH_OK) return status;
    printf("XB9_120_GRAPH_VALIDATE_OK total=%zu images=%zu\\n", total, image_count); fflush(stdout);
    if (total > node_capacity)
        return XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED;
    if (total == 0u) return XB9_OBJC_CLASS_GRAPH_OK;
    for (i = 0u; i < image_count; ++i) {
        image_bases[i] = cursor;
        cursor += images[i].class_count;
    }
    if (total > SIZE_MAX / sizeof(*staged) ||
        total > SIZE_MAX / sizeof(*parents))
        return XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED;
    puts("XB9_120_GRAPH_ALLOC_BEGIN"); fflush(stdout);
    staged = (xb9_objc_class_graph_node *)calloc(total, sizeof(*staged));
    parents = (size_t *)malloc(total * sizeof(*parents));
    colors = (uint8_t *)calloc(total, sizeof(*colors));
    if (staged == NULL || parents == NULL || colors == NULL) {
        status = XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED;
        goto cleanup;
    }
    puts("XB9_120_GRAPH_ALLOC_OK"); fflush(stdout);
    for (i = 0u; i < image_count; ++i) {
        size_t j;
        for (j = 0u; j < images[i].class_count; ++j) {
            printf("XB9_120_GRAPH_RESOLVE %zu %zu\\n", i, j); fflush(stdout);
            status = resolve_parent(images, image_count, i, j,
                image_bases, &staged[cursor], &parents[cursor]);
            if (status != XB9_OBJC_CLASS_GRAPH_OK) goto cleanup;
            ++cursor;
        }
    }
    puts("XB9_120_GRAPH_RESOLVE_OK"); fflush(stdout);
    {
        int cycle_status;
        size_t debug_index;
        for (debug_index = 0u; debug_index < total; ++debug_index)
            printf("XB9_120_PARENT[%zu]=%zu\\n", debug_index, parents[debug_index]);
        cycle_status = graph_has_cycle(parents, total, colors);
        printf("XB9_120_CYCLE_STATUS=%d\\n", cycle_status);
        fflush(stdout);
        if (cycle_status != 0) {
            status = cycle_status > 0
                ? XB9_OBJC_CLASS_GRAPH_CYCLE_DETECTED
                : XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA;
            goto cleanup;
        }
    }
    puts("XB9_120_GRAPH_CYCLE_CHECK_OK"); fflush(stdout);
    memcpy(out_nodes, staged, total * sizeof(*staged));
    puts("XB9_120_GRAPH_COPY_OK"); fflush(stdout);
    *out_node_count = total;
    status = XB9_OBJC_CLASS_GRAPH_OK;
cleanup:
    puts("XB9_120_GRAPH_CLEANUP"); fflush(stdout);
    free(staged);
    free(parents);
    free(colors);
    return status;
}
const char *xb9_objc_class_graph_status_name(
    xb9_objc_class_graph_status status) {
    switch (status) {
    case XB9_OBJC_CLASS_GRAPH_OK: return "ok";
    case XB9_OBJC_CLASS_GRAPH_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA: return "malformed_metadata";
    case XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB9_OBJC_CLASS_GRAPH_CYCLE_DETECTED: return "cycle_detected";
    default: return "unknown";
    }
}
