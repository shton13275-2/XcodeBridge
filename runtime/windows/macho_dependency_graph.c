#include "macho_dependency_graph.h"

#include <string.h>

static int xb_graph_valid_name(const char *name) {
    size_t i;
    for (i = 0; i < XB_DYLD_GRAPH_NAME_CAPACITY; ++i) {
        if (name[i] == '\0') return i != 0u;
    }
    return 0;
}

xb_dyld_graph_status xb_dyld_plan_initialization_order(
    const xb_dyld_graph_image *images,
    size_t image_count,
    const xb_dyld_graph_edge *edges,
    size_t edge_count,
    uint32_t *order,
    size_t order_capacity,
    size_t *order_count) {
    size_t remaining[XB_DYLD_GRAPH_MAX_IMAGES];
    uint32_t staged_order[XB_DYLD_GRAPH_MAX_IMAGES];
    uint8_t emitted[XB_DYLD_GRAPH_MAX_IMAGES];
    size_t i, j, produced;

    if (order_count == NULL) return XB_DYLD_GRAPH_INVALID_ARGUMENT;
    *order_count = 0u;
    if (images == NULL || order == NULL ||
        (edge_count != 0u && edges == NULL))
        return XB_DYLD_GRAPH_INVALID_ARGUMENT;
    if (image_count == 0u || image_count > XB_DYLD_GRAPH_MAX_IMAGES ||
        edge_count > XB_DYLD_GRAPH_MAX_EDGES ||
        order_capacity < image_count)
        return XB_DYLD_GRAPH_CAPACITY_EXCEEDED;

    memset(emitted, 0, sizeof(emitted));
    for (i = 0; i < image_count; ++i) {
        if (!xb_graph_valid_name(images[i].install_name))
            return XB_DYLD_GRAPH_MALFORMED;
        remaining[i] = 0u;
        for (j = 0; j < i; ++j) {
            if (strcmp(images[i].install_name, images[j].install_name) == 0)
                return XB_DYLD_GRAPH_DUPLICATE_IMAGE;
        }
    }

    for (i = 0; i < edge_count; ++i) {
        uint32_t dependent = edges[i].dependent_index;
        uint32_t dependency = edges[i].dependency_index;
        if ((size_t)dependent >= image_count ||
            (size_t)dependency >= image_count)
            return XB_DYLD_GRAPH_MALFORMED;
        if (dependent == dependency) return XB_DYLD_GRAPH_CYCLE;
        for (j = 0; j < i; ++j) {
            if (edges[j].dependent_index == dependent &&
                edges[j].dependency_index == dependency)
                return XB_DYLD_GRAPH_DUPLICATE_EDGE;
        }
        ++remaining[dependent];
    }

    produced = 0u;
    while (produced < image_count) {
        size_t selected = image_count;
        for (i = 0; i < image_count; ++i) {
            if (emitted[i] == 0u && remaining[i] == 0u) {
                selected = i;
                break;
            }
        }
        if (selected == image_count) return XB_DYLD_GRAPH_CYCLE;

        emitted[selected] = 1u;
        staged_order[produced++] = (uint32_t)selected;
        for (i = 0; i < edge_count; ++i) {
            if ((size_t)edges[i].dependency_index == selected) {
                size_t dependent = (size_t)edges[i].dependent_index;
                if (remaining[dependent] == 0u)
                    return XB_DYLD_GRAPH_MALFORMED;
                --remaining[dependent];
            }
        }
    }

    for (i = 0; i < produced; ++i) order[i] = staged_order[i];
    *order_count = produced;
    return XB_DYLD_GRAPH_OK;
}

const char *xb_dyld_graph_status_name(xb_dyld_graph_status status) {
    switch (status) {
    case XB_DYLD_GRAPH_OK: return "ok";
    case XB_DYLD_GRAPH_INVALID_ARGUMENT: return "invalid_argument";
    case XB_DYLD_GRAPH_MALFORMED: return "malformed";
    case XB_DYLD_GRAPH_DUPLICATE_IMAGE: return "duplicate_image";
    case XB_DYLD_GRAPH_DUPLICATE_EDGE: return "duplicate_edge";
    case XB_DYLD_GRAPH_CYCLE: return "cycle";
    case XB_DYLD_GRAPH_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
