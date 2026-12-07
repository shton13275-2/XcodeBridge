#include "macho_dependency_inventory.h"
#include "macho_dependency_graph.h"

#include <stdio.h>
#include <string.h>

static int expect_failure(const xb_macho_inventory_image *images,
                          size_t image_count,
                          xb_macho_inventory_status expected) {
    xb_macho_inventory_edge edges[XB_MACHO_INVENTORY_MAX_EDGES];
    size_t count = 77u, i;
    memset(edges, 0xA5, sizeof(edges));
    if (xb_macho_build_dependency_edges(images, image_count, edges,
            XB_MACHO_INVENTORY_MAX_EDGES, &count) != expected || count != 0u)
        return 0;
    for (i = 0u; i < sizeof(edges); ++i) {
        if (((const unsigned char *)edges)[i] != 0xA5u) return 0;
    }
    return 1;
}

int main(void) {
    static const char *app_deps[] = { "@rpath/LibraryA", "@rpath/LibraryB" };
    static const char *library_a_deps[] = { "@rpath/Core" };
    static const char *library_b_deps[] = { "@rpath/Core" };
    xb_macho_inventory_image images[4] = {
        { "@rpath/App", app_deps, 2u },
        { "@rpath/LibraryA", library_a_deps, 1u },
        { "@rpath/LibraryB", library_b_deps, 1u },
        { "@rpath/Core", NULL, 0u }
    };
    xb_macho_inventory_edge edges[8];
    xb_dyld_graph_image graph_images[4];
    xb_dyld_graph_edge graph_edges[8];
    uint32_t order[4] = { 99u, 99u, 99u, 99u };
    size_t edge_count = 0u, order_count = 0u, i;

    if (xb_macho_build_dependency_edges(images, 4u, edges, 8u,
            &edge_count) != XB_MACHO_INVENTORY_OK || edge_count != 4u)
        return 1;
    for (i = 0u; i < 4u; ++i) {
        memset(graph_images[i].install_name, 0,
               sizeof(graph_images[i].install_name));
        memcpy(graph_images[i].install_name, images[i].install_name,
               strlen(images[i].install_name));
    }
    for (i = 0u; i < edge_count; ++i) {
        graph_edges[i].dependent_index = edges[i].dependent_index;
        graph_edges[i].dependency_index = edges[i].dependency_index;
    }
    if (xb_dyld_plan_initialization_order(graph_images, 4u, graph_edges,
            edge_count, order, 4u, &order_count) != XB_DYLD_GRAPH_OK ||
        order_count != 4u || order[0] != 3u || order[1] != 1u ||
        order[2] != 2u || order[3] != 0u)
        return 2;

    {
        static const char *missing[] = { "@rpath/NotPresent" };
        xb_macho_inventory_image bad[] = {
            { "@rpath/App", missing, 1u }
        };
        if (!expect_failure(bad, 1u, XB_MACHO_INVENTORY_MISSING_DEPENDENCY))
            return 3;
    }
    {
        static const char *self[] = { "@rpath/App" };
        xb_macho_inventory_image bad[] = {
            { "@rpath/App", self, 1u }
        };
        if (!expect_failure(bad, 1u, XB_MACHO_INVENTORY_SELF_DEPENDENCY))
            return 4;
    }
    {
        static const char *duplicate[] = { "@rpath/Core", "@rpath/Core" };
        xb_macho_inventory_image bad[] = {
            { "@rpath/App", duplicate, 2u },
            { "@rpath/Core", NULL, 0u }
        };
        if (!expect_failure(bad, 2u,
                XB_MACHO_INVENTORY_DUPLICATE_DEPENDENCY))
            return 5;
    }
    {
        xb_macho_inventory_image bad[] = {
            { "@rpath/Same", NULL, 0u },
            { "@rpath/Same", NULL, 0u }
        };
        if (!expect_failure(bad, 2u, XB_MACHO_INVENTORY_DUPLICATE_IMAGE))
            return 6;
    }
    {
        xb_macho_inventory_edge small[2];
        size_t small_count = 99u;
        if (xb_macho_build_dependency_edges(images, 4u, small, 2u,
                &small_count) != XB_MACHO_INVENTORY_CAPACITY_EXCEEDED ||
            small_count != 0u)
            return 7;
    }

    puts("XB9_24_MACHO_DEPENDENCY_INVENTORY_OK");
    return 0;
}
