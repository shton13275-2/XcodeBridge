#include "macho_image_lifecycle.h"

#include <string.h>

static int xb_lifecycle_copy_name(char destination[XB_IMAGE_LIFECYCLE_NAME_CAPACITY],
                                  const char *source) {
    size_t length = 0u;
    if (source == NULL) return 0;
    while (length < XB_IMAGE_LIFECYCLE_NAME_CAPACITY &&
           source[length] != '\0') {
        ++length;
    }
    if (length == 0u || length >= XB_IMAGE_LIFECYCLE_NAME_CAPACITY)
        return 0;
    memset(destination, 0, XB_IMAGE_LIFECYCLE_NAME_CAPACITY);
    memcpy(destination, source, length + 1u);
    return 1;
}

static int xb_lifecycle_would_cycle(
    const xb_image_lifecycle_registry *registry,
    uint32_t dependent,
    uint32_t dependency) {
    uint8_t visited[XB_IMAGE_LIFECYCLE_MAX_IMAGES];
    uint32_t queue[XB_IMAGE_LIFECYCLE_MAX_IMAGES];
    size_t read_index = 0u, write_index = 0u, i;

    memset(visited, 0, sizeof(visited));
    queue[write_index++] = dependency;
    visited[dependency] = 1u;

    while (read_index < write_index) {
        uint32_t current = queue[read_index++];
        if (current == dependent) return 1;
        for (i = 0u; i < registry->edge_count; ++i) {
            uint32_t next;
            if (registry->edges[i].dependent_index != current) continue;
            next = registry->edges[i].dependency_index;
            if (visited[next] == 0u) {
                visited[next] = 1u;
                queue[write_index++] = next;
            }
        }
    }
    return 0;
}

void xb_image_lifecycle_registry_init(xb_image_lifecycle_registry *registry) {
    if (registry != NULL) memset(registry, 0, sizeof(*registry));
}

xb_image_lifecycle_status xb_image_lifecycle_add_image(
    xb_image_lifecycle_registry *registry,
    const char *install_name,
    uint32_t *image_index) {
    char staged_name[XB_IMAGE_LIFECYCLE_NAME_CAPACITY];
    size_t i;

    if (registry == NULL || image_index == NULL)
        return XB_IMAGE_LIFECYCLE_INVALID_ARGUMENT;
    if (!xb_lifecycle_copy_name(staged_name, install_name))
        return XB_IMAGE_LIFECYCLE_MALFORMED;
    if (registry->image_count > XB_IMAGE_LIFECYCLE_MAX_IMAGES ||
        registry->edge_count > XB_IMAGE_LIFECYCLE_MAX_EDGES)
        return XB_IMAGE_LIFECYCLE_MALFORMED;
    if (registry->image_count == XB_IMAGE_LIFECYCLE_MAX_IMAGES)
        return XB_IMAGE_LIFECYCLE_CAPACITY_EXCEEDED;

    for (i = 0u; i < registry->image_count; ++i) {
        if (strcmp(registry->images[i].install_name, staged_name) == 0)
            return XB_IMAGE_LIFECYCLE_DUPLICATE_IMAGE;
    }

    *image_index = (uint32_t)registry->image_count;
    memcpy(registry->images[registry->image_count].install_name,
           staged_name, sizeof(staged_name));
    registry->images[registry->image_count].state = XB_IMAGE_DISCOVERED;
    ++registry->image_count;
    return XB_IMAGE_LIFECYCLE_OK;
}

xb_image_lifecycle_status xb_image_lifecycle_add_dependency(
    xb_image_lifecycle_registry *registry,
    uint32_t dependent_index,
    uint32_t dependency_index) {
    size_t i;

    if (registry == NULL) return XB_IMAGE_LIFECYCLE_INVALID_ARGUMENT;
    if (registry->image_count > XB_IMAGE_LIFECYCLE_MAX_IMAGES ||
        registry->edge_count > XB_IMAGE_LIFECYCLE_MAX_EDGES)
        return XB_IMAGE_LIFECYCLE_MALFORMED;
    if ((size_t)dependent_index >= registry->image_count ||
        (size_t)dependency_index >= registry->image_count)
        return XB_IMAGE_LIFECYCLE_MALFORMED;
    if (dependent_index == dependency_index)
        return XB_IMAGE_LIFECYCLE_DEPENDENCY_CYCLE;
    if (registry->images[dependent_index].state != XB_IMAGE_DISCOVERED ||
        registry->images[dependency_index].state != XB_IMAGE_DISCOVERED)
        return XB_IMAGE_LIFECYCLE_BAD_TRANSITION;
    if (registry->edge_count == XB_IMAGE_LIFECYCLE_MAX_EDGES)
        return XB_IMAGE_LIFECYCLE_CAPACITY_EXCEEDED;

    for (i = 0u; i < registry->edge_count; ++i) {
        if (registry->edges[i].dependent_index == dependent_index &&
            registry->edges[i].dependency_index == dependency_index)
            return XB_IMAGE_LIFECYCLE_DUPLICATE_DEPENDENCY;
    }
    if (xb_lifecycle_would_cycle(registry, dependent_index, dependency_index))
        return XB_IMAGE_LIFECYCLE_DEPENDENCY_CYCLE;

    registry->edges[registry->edge_count].dependent_index = dependent_index;
    registry->edges[registry->edge_count].dependency_index = dependency_index;
    ++registry->edge_count;
    return XB_IMAGE_LIFECYCLE_OK;
}

xb_image_lifecycle_status xb_image_lifecycle_advance(
    xb_image_lifecycle_registry *registry,
    uint32_t image_index,
    xb_image_lifecycle_state next_state) {
    xb_image_lifecycle_state current;
    size_t i;

    if (registry == NULL) return XB_IMAGE_LIFECYCLE_INVALID_ARGUMENT;
    if (registry->image_count > XB_IMAGE_LIFECYCLE_MAX_IMAGES ||
        registry->edge_count > XB_IMAGE_LIFECYCLE_MAX_EDGES ||
        (size_t)image_index >= registry->image_count)
        return XB_IMAGE_LIFECYCLE_MALFORMED;
    if (next_state < XB_IMAGE_VALIDATED ||
        next_state > XB_IMAGE_INITIALIZED)
        return XB_IMAGE_LIFECYCLE_BAD_TRANSITION;

    current = registry->images[image_index].state;
    if (current < XB_IMAGE_DISCOVERED ||
        current >= XB_IMAGE_INITIALIZED ||
        next_state != (xb_image_lifecycle_state)(current + 1))
        return XB_IMAGE_LIFECYCLE_BAD_TRANSITION;

    if (next_state >= XB_IMAGE_MAPPED) {
        for (i = 0u; i < registry->edge_count; ++i) {
            uint32_t dependency;
            if (registry->edges[i].dependent_index != image_index) continue;
            dependency = registry->edges[i].dependency_index;
            if (registry->images[dependency].state < next_state)
                return XB_IMAGE_LIFECYCLE_DEPENDENCY_NOT_READY;
        }
    }

    registry->images[image_index].state = next_state;
    return XB_IMAGE_LIFECYCLE_OK;
}

const char *xb_image_lifecycle_status_name(xb_image_lifecycle_status status) {
    switch (status) {
    case XB_IMAGE_LIFECYCLE_OK: return "ok";
    case XB_IMAGE_LIFECYCLE_INVALID_ARGUMENT: return "invalid_argument";
    case XB_IMAGE_LIFECYCLE_MALFORMED: return "malformed";
    case XB_IMAGE_LIFECYCLE_DUPLICATE_IMAGE: return "duplicate_image";
    case XB_IMAGE_LIFECYCLE_DUPLICATE_DEPENDENCY: return "duplicate_dependency";
    case XB_IMAGE_LIFECYCLE_DEPENDENCY_CYCLE: return "dependency_cycle";
    case XB_IMAGE_LIFECYCLE_BAD_TRANSITION: return "bad_transition";
    case XB_IMAGE_LIFECYCLE_DEPENDENCY_NOT_READY: return "dependency_not_ready";
    case XB_IMAGE_LIFECYCLE_CAPACITY_EXCEEDED: return "capacity_exceeded";
    default: return "unknown";
    }
}
