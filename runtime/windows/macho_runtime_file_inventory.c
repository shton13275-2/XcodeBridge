#include "macho_runtime_file_inventory.h"

#include <stdlib.h>
#include <string.h>

static int xb_runtime_file_copy_bounded(
    char *destination,
    size_t destination_capacity,
    const char *source) {
    size_t length = 0u;

    if (destination == NULL || destination_capacity == 0u || source == NULL)
        return 0;
    while (length < destination_capacity && source[length] != '\0')
        ++length;
    if (length == 0u || length >= destination_capacity) return 0;
    memcpy(destination, source, length);
    destination[length] = '\0';
    return 1;
}

static void xb_runtime_file_set_diagnostic(
    xb_macho_runtime_file_inventory_diagnostic *diagnostic,
    xb_macho_runtime_file_inventory_status status,
    uint32_t failed_image_index) {
    if (diagnostic == NULL) return;
    memset(diagnostic, 0, sizeof(*diagnostic));
    diagnostic->status = status;
    diagnostic->failed_image_index = failed_image_index;
}

xb_macho_runtime_file_inventory_status
xb_macho_build_runtime_file_inventory(
    const xb_macho_runtime_file_input *inputs,
    size_t image_count,
    uint32_t requested_cpu_type,
    xb_macho_runtime_file_inventory *out_inventory,
    xb_macho_runtime_file_inventory_diagnostic *diagnostic) {
    xb_macho_runtime_file_inventory *staged;
    xb_macho_inventory_image inventory_images[XB_MACHO_RUNTIME_FILE_MAX_IMAGES];
    const char *dependency_names[XB_MACHO_RUNTIME_FILE_MAX_IMAGES]
                                [XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    xb_dyld_graph_image graph_images[XB_MACHO_RUNTIME_FILE_MAX_IMAGES];
    xb_dyld_graph_edge graph_edges[XB_MACHO_INVENTORY_MAX_EDGES];
    size_t i, j;

    xb_runtime_file_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT,
        UINT32_MAX);
    if (inputs == NULL || out_inventory == NULL || image_count == 0u)
        return XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT;
    if (image_count > XB_MACHO_RUNTIME_FILE_MAX_IMAGES) {
        xb_runtime_file_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED,
            UINT32_MAX);
        return XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED;
    }
    if (requested_cpu_type != XB_MACHO_CPU_TYPE_X86_64 &&
        requested_cpu_type != XB_MACHO_CPU_TYPE_ARM64) {
        xb_runtime_file_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT,
            UINT32_MAX);
        return XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT;
    }

    staged = (xb_macho_runtime_file_inventory *)calloc(1u, sizeof(*staged));
    if (staged == NULL) {
        xb_runtime_file_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED,
            UINT32_MAX);
        return XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED;
    }
    staged->image_count = image_count;

    memset(inventory_images, 0, sizeof(inventory_images));
    memset(dependency_names, 0, sizeof(dependency_names));
    memset(graph_images, 0, sizeof(graph_images));
    memset(graph_edges, 0, sizeof(graph_edges));

    for (i = 0u; i < image_count; ++i) {
        xb_dylib_dependency metadata[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
        char runpaths[XB_DYLIB_METADATA_MAX_RPATHS]
                     [XB_DYLIB_METADATA_NAME_CAPACITY];
        size_t metadata_count = 0u;
        size_t runpath_count = 0u;
        size_t id_count = 0u;
        uint64_t slice_offset = 0u;
        uint64_t slice_size = 0u;
        xb_macho_file_reader_status reader_status;

        if (!xb_runtime_file_copy_bounded(
                staged->images[i].file_path,
                sizeof(staged->images[i].file_path),
                inputs[i].utf8_path)) {
            xb_runtime_file_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT,
                (uint32_t)i);
            free(staged);
            return XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT;
        }

        reader_status = xb_macho_read_file_metadata_for_arch(
            requested_cpu_type, inputs[i].utf8_path,
            metadata, XB_DYLIB_METADATA_MAX_DEPENDENCIES, &metadata_count,
            runpaths, XB_DYLIB_METADATA_MAX_RPATHS, &runpath_count,
            &slice_offset, &slice_size);
        if (reader_status != XB_MACHO_FILE_READER_OK) {
            xb_runtime_file_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_FILE_INVENTORY_FILE_METADATA_FAILED,
                (uint32_t)i);
            if (diagnostic != NULL)
                diagnostic->file_reader_status = reader_status;
            free(staged);
            return XB_MACHO_RUNTIME_FILE_INVENTORY_FILE_METADATA_FAILED;
        }

        for (j = 0u; j < metadata_count; ++j) {
            if (metadata[j].command == XB_MACHO_LC_ID_DYLIB) {
                if (++id_count > 1u) {
                    xb_runtime_file_set_diagnostic(
                        diagnostic,
                        XB_MACHO_RUNTIME_FILE_INVENTORY_DUPLICATE_IMAGE_ID,
                        (uint32_t)i);
                    free(staged);
                    return XB_MACHO_RUNTIME_FILE_INVENTORY_DUPLICATE_IMAGE_ID;
                }
                memcpy(staged->images[i].install_name,
                       metadata[j].install_name,
                       sizeof(staged->images[i].install_name));
            } else {
                size_t dependency_index =
                    staged->images[i].dependency_count;
                if (dependency_index >= XB_DYLIB_METADATA_MAX_DEPENDENCIES) {
                    xb_runtime_file_set_diagnostic(
                        diagnostic,
                        XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED,
                        (uint32_t)i);
                    free(staged);
                    return XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED;
                }
                memcpy(staged->images[i].dependencies[dependency_index],
                       metadata[j].install_name,
                       sizeof(staged->images[i].dependencies[dependency_index]));
                ++staged->images[i].dependency_count;
            }
        }

        if (id_count == 0u) {
            xb_runtime_file_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_MISSING_IMAGE_ID,
                (uint32_t)i);
            free(staged);
            return XB_MACHO_RUNTIME_FILE_INVENTORY_MISSING_IMAGE_ID;
        }

        staged->images[i].cpu_type = requested_cpu_type;
        staged->images[i].selected_slice_offset = slice_offset;
        staged->images[i].selected_slice_size = slice_size;
        staged->images[i].runpath_count = runpath_count;
        for (j = 0u; j < runpath_count; ++j) {
            memcpy(staged->images[i].runpaths[j], runpaths[j],
                   sizeof(staged->images[i].runpaths[j]));
        }

        inventory_images[i].install_name = staged->images[i].install_name;
        inventory_images[i].dependencies = dependency_names[i];
        inventory_images[i].dependency_count =
            staged->images[i].dependency_count;
        for (j = 0u; j < staged->images[i].dependency_count; ++j) {
            dependency_names[i][j] = staged->images[i].dependencies[j];
        }

        memcpy(graph_images[i].install_name,
               staged->images[i].install_name,
               sizeof(graph_images[i].install_name));
    }

    {
        xb_macho_inventory_status inventory_status =
            xb_macho_build_dependency_edges(
                inventory_images, image_count, staged->edges,
                XB_MACHO_INVENTORY_MAX_EDGES, &staged->edge_count);
        if (inventory_status != XB_MACHO_INVENTORY_OK) {
            xb_runtime_file_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_FILE_INVENTORY_DEPENDENCY_FAILED,
                UINT32_MAX);
            if (diagnostic != NULL)
                diagnostic->dependency_status = inventory_status;
            free(staged);
            return XB_MACHO_RUNTIME_FILE_INVENTORY_DEPENDENCY_FAILED;
        }
    }

    for (i = 0u; i < staged->edge_count; ++i) {
        graph_edges[i].dependent_index = staged->edges[i].dependent_index;
        graph_edges[i].dependency_index = staged->edges[i].dependency_index;
    }

    {
        xb_dyld_graph_status graph_status =
            xb_dyld_plan_initialization_order(
                graph_images, image_count, graph_edges, staged->edge_count,
                staged->dependency_order, XB_MACHO_RUNTIME_FILE_MAX_IMAGES,
                &staged->order_count);
        if (graph_status != XB_DYLD_GRAPH_OK) {
            xb_runtime_file_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_GRAPH_FAILED,
                UINT32_MAX);
            if (diagnostic != NULL)
                diagnostic->graph_status = graph_status;
            free(staged);
            return XB_MACHO_RUNTIME_FILE_INVENTORY_GRAPH_FAILED;
        }
    }

    *out_inventory = *staged;
    free(staged);
    xb_runtime_file_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_FILE_INVENTORY_OK, UINT32_MAX);
    return XB_MACHO_RUNTIME_FILE_INVENTORY_OK;
}

const char *xb_macho_runtime_file_inventory_status_name(
    xb_macho_runtime_file_inventory_status status) {
    switch (status) {
    case XB_MACHO_RUNTIME_FILE_INVENTORY_OK: return "ok";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_INVALID_ARGUMENT:
        return "invalid_argument";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_CAPACITY_EXCEEDED:
        return "capacity_exceeded";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_FILE_METADATA_FAILED:
        return "file_metadata_failed";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_MISSING_IMAGE_ID:
        return "missing_image_id";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_DUPLICATE_IMAGE_ID:
        return "duplicate_image_id";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_DEPENDENCY_FAILED:
        return "dependency_failed";
    case XB_MACHO_RUNTIME_FILE_INVENTORY_GRAPH_FAILED:
        return "graph_failed";
    default: return "unknown";
    }
}
