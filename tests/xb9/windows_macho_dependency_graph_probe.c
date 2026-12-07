#include "macho_dependency_graph.h"

#include <stdio.h>
#include <string.h>

static void set_name(xb_dyld_graph_image *image, const char *name) {
    size_t length = strlen(name);
    memset(image->install_name, 0, sizeof(image->install_name));
    memcpy(image->install_name, name, length);
}

static int expect_failure(const xb_dyld_graph_image *images,
                          size_t image_count,
                          const xb_dyld_graph_edge *edges,
                          size_t edge_count,
                          xb_dyld_graph_status expected) {
    uint32_t order[XB_DYLD_GRAPH_MAX_IMAGES];
    size_t count = 99u, i;
    for (i = 0; i < XB_DYLD_GRAPH_MAX_IMAGES; ++i) order[i] = UINT32_C(0xA5A5A5A5);
    if (xb_dyld_plan_initialization_order(images, image_count, edges,
            edge_count, order, XB_DYLD_GRAPH_MAX_IMAGES, &count) != expected)
        return 0;
    if (count != 0u) return 0;
    for (i = 0; i < XB_DYLD_GRAPH_MAX_IMAGES; ++i) {
        if (order[i] != UINT32_C(0xA5A5A5A5)) return 0;
    }
    return 1;
}

int main(void) {
    xb_dyld_graph_image images[4];
    xb_dyld_graph_edge edges[4] = {
        { 0u, 1u }, { 0u, 2u }, { 1u, 3u }, { 2u, 3u }
    };
    uint32_t order[4] = { 99u, 99u, 99u, 99u };
    size_t count = 0u;

    set_name(&images[0], "@rpath/App");
    set_name(&images[1], "@rpath/LibraryA");
    set_name(&images[2], "@rpath/LibraryB");
    set_name(&images[3], "@rpath/Core");

    if (xb_dyld_plan_initialization_order(images, 4u, edges, 4u,
            order, 4u, &count) != XB_DYLD_GRAPH_OK ||
        count != 4u || order[0] != 3u || order[1] != 1u ||
        order[2] != 2u || order[3] != 0u)
        return 1;

    {
        xb_dyld_graph_edge cycle[2] = { { 0u, 1u }, { 1u, 0u } };
        if (!expect_failure(images, 4u, cycle, 2u, XB_DYLD_GRAPH_CYCLE))
            return 2;
    }
    {
        xb_dyld_graph_edge self[1] = { { 2u, 2u } };
        if (!expect_failure(images, 4u, self, 1u, XB_DYLD_GRAPH_CYCLE))
            return 3;
    }
    {
        xb_dyld_graph_edge duplicate[2] = { { 0u, 1u }, { 0u, 1u } };
        if (!expect_failure(images, 4u, duplicate, 2u,
                            XB_DYLD_GRAPH_DUPLICATE_EDGE))
            return 4;
    }
    {
        xb_dyld_graph_edge invalid[1] = { { 4u, 0u } };
        if (!expect_failure(images, 4u, invalid, 1u,
                            XB_DYLD_GRAPH_MALFORMED))
            return 5;
    }
    {
        xb_dyld_graph_image duplicate_images[2];
        set_name(&duplicate_images[0], "@rpath/Same");
        set_name(&duplicate_images[1], "@rpath/Same");
        if (!expect_failure(duplicate_images, 2u, NULL, 0u,
                            XB_DYLD_GRAPH_DUPLICATE_IMAGE))
            return 6;
    }
    {
        xb_dyld_graph_image bad_images[1];
        memset(&bad_images[0], 'X', sizeof(bad_images[0]));
        if (!expect_failure(bad_images, 1u, NULL, 0u,
                            XB_DYLD_GRAPH_MALFORMED))
            return 7;
    }

    puts("XB9_22_DEPENDENCY_GRAPH_OK");
    return 0;
}
