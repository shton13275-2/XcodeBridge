#include "macho_dependency_inventory.h"

#include <string.h>

static int xb_inventory_valid_name(const char *name) {
    size_t length = 0u;
    if (name == NULL) return 0;
    while (length < XB_MACHO_INVENTORY_NAME_CAPACITY && name[length] != '\0')
        ++length;
    return length > 0u && length < XB_MACHO_INVENTORY_NAME_CAPACITY;
}

static int xb_inventory_find_image(const xb_macho_inventory_image *images,
                                   size_t image_count,
                                   const char *name,
                                   size_t *found_index) {
    size_t i;
    for (i = 0u; i < image_count; ++i) {
        if (strcmp(images[i].install_name, name) == 0) {
            *found_index = i;
            return 1;
        }
    }
    return 0;
}

xb_macho_inventory_status xb_macho_build_dependency_edges(
    const xb_macho_inventory_image *images,
    size_t image_count,
    xb_macho_inventory_edge *edges,
    size_t edge_capacity,
    size_t *edge_count) {
    xb_macho_inventory_edge staged[XB_MACHO_INVENTORY_MAX_EDGES];
    size_t staged_count = 0u;
    size_t i, j, k;

    if (edge_count == NULL) return XB_MACHO_INVENTORY_INVALID_ARGUMENT;
    *edge_count = 0u;
    if (images == NULL || edges == NULL || image_count == 0u)
        return XB_MACHO_INVENTORY_INVALID_ARGUMENT;
    if (image_count > XB_MACHO_INVENTORY_MAX_IMAGES)
        return XB_MACHO_INVENTORY_CAPACITY_EXCEEDED;

    for (i = 0u; i < image_count; ++i) {
        if (!xb_inventory_valid_name(images[i].install_name) ||
            images[i].dependency_count > XB_MACHO_INVENTORY_MAX_DEPENDENCIES ||
            (images[i].dependency_count != 0u &&
             images[i].dependencies == NULL))
            return XB_MACHO_INVENTORY_MALFORMED;
        for (j = 0u; j < i; ++j) {
            if (strcmp(images[i].install_name, images[j].install_name) == 0)
                return XB_MACHO_INVENTORY_DUPLICATE_IMAGE;
        }
    }

    for (i = 0u; i < image_count; ++i) {
        for (j = 0u; j < images[i].dependency_count; ++j) {
            size_t dependency_index = 0u;
            const char *dependency_name = images[i].dependencies[j];

            if (!xb_inventory_valid_name(dependency_name))
                return XB_MACHO_INVENTORY_MALFORMED;
            for (k = 0u; k < j; ++k) {
                if (strcmp(images[i].dependencies[k], dependency_name) == 0)
                    return XB_MACHO_INVENTORY_DUPLICATE_DEPENDENCY;
            }
            if (!xb_inventory_find_image(images, image_count,
                                         dependency_name, &dependency_index))
                return XB_MACHO_INVENTORY_MISSING_DEPENDENCY;
            if (dependency_index == i)
                return XB_MACHO_INVENTORY_SELF_DEPENDENCY;
            if (staged_count == XB_MACHO_INVENTORY_MAX_EDGES)
                return XB_MACHO_INVENTORY_CAPACITY_EXCEEDED;
            staged[staged_count].dependent_index = (uint32_t)i;
            staged[staged_count].dependency_index =
                (uint32_t)dependency_index;
            ++staged_count;
        }
    }

    if (staged_count > edge_capacity)
        return XB_MACHO_INVENTORY_CAPACITY_EXCEEDED;
    for (i = 0u; i < staged_count; ++i) edges[i] = staged[i];
    *edge_count = staged_count;
    return XB_MACHO_INVENTORY_OK;
}

const char *xb_macho_inventory_status_name(xb_macho_inventory_status status) {
    switch (status) {
    case XB_MACHO_INVENTORY_OK: return "ok";
    case XB_MACHO_INVENTORY_INVALID_ARGUMENT: return "invalid_argument";
    case XB_MACHO_INVENTORY_MALFORMED: return "malformed";
    case XB_MACHO_INVENTORY_DUPLICATE_IMAGE: return "duplicate_image";
    case XB_MACHO_INVENTORY_DUPLICATE_DEPENDENCY: return "duplicate_dependency";
    case XB_MACHO_INVENTORY_MISSING_DEPENDENCY: return "missing_dependency";
    case XB_MACHO_INVENTORY_SELF_DEPENDENCY: return "self_dependency";
    case XB_MACHO_INVENTORY_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
