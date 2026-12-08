#include "macho_runtime_dependency_mapping.h"
#include "macho_runtime_classic_binding.h"

#include <stdlib.h>
#include <string.h>

#define XB_MACHO_DYLIB_MAPPING_FILE_LIMIT (64u * 1024u * 1024u)

static int xb_mapping_valid_name(
    const char *name,
    size_t capacity) {
    size_t i;
    if (name == NULL) return 0;
    for (i = 0u; i < capacity; ++i) {
        if (name[i] == '\0') return i != 0u;
    }
    return 0;
}

static void xb_mapping_set_diagnostic(
    xb_macho_runtime_dependency_mapping_diagnostic *diagnostic,
    xb_macho_runtime_dependency_mapping_status status,
    uint32_t image_index,
    uint32_t dependency_index) {
    if (diagnostic == NULL) return;
    memset(diagnostic, 0, sizeof(*diagnostic));
    diagnostic->status = status;
    diagnostic->failed_discovery_image_index = image_index;
    diagnostic->failed_dependency_index = dependency_index;
}

static int xb_mapping_edge_count_for(
    const xb_macho_runtime_discovery_result *discovery,
    uint32_t dependent_index,
    uint32_t dependency_index) {
    size_t i;
    int matches = 0;
    for (i = 0u; i < discovery->edge_count; ++i) {
        if (discovery->edges[i].dependent_index == dependent_index &&
            discovery->edges[i].dependency_index == dependency_index)
            ++matches;
    }
    return matches;
}

static int xb_mapping_validate_discovery(
    const xb_macho_runtime_discovery_result *discovery) {
    size_t i, j;
    size_t resolved_count = 0u;

    if (discovery == NULL || discovery->image_count == 0u ||
        discovery->image_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES ||
        discovery->edge_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_EDGES ||
        discovery->order_count != discovery->image_count ||
        discovery->images[0].is_root == 0u)
        return 0;

    for (i = 0u; i < discovery->image_count; ++i) {
        const xb_macho_runtime_discovered_image *image =
            &discovery->images[i];
        if ((i != 0u && image->is_root != 0u) ||
            !xb_mapping_valid_name(image->macho_path,
                sizeof(image->macho_path)) ||
            !xb_mapping_valid_name(image->host_path,
                sizeof(image->host_path)) ||
            !xb_mapping_valid_name(image->install_name,
                sizeof(image->install_name)) ||
            image->dependency_count > XB_DYLIB_METADATA_MAX_DEPENDENCIES ||
            image->runpath_count > XB_DYLIB_METADATA_MAX_RPATHS)
            return 0;
        for (j = 0u; j < image->runpath_count; ++j) {
            if (!xb_mapping_valid_name(image->runpaths[j],
                    sizeof(image->runpaths[j])))
                return 0;
        }

        for (j = 0u; j < image->dependency_count; ++j) {
            const xb_macho_runtime_discovered_dependency *dependency =
                &image->dependencies[j];
            if (!xb_mapping_valid_name(dependency->install_name,
                    sizeof(dependency->install_name)))
                return 0;
            if (dependency->load_command != XB_MACHO_LC_LOAD_DYLIB &&
                dependency->load_command != XB_MACHO_LC_LOAD_WEAK_DYLIB &&
                dependency->load_command != XB_MACHO_LC_REEXPORT_DYLIB &&
                dependency->load_command != XB_MACHO_LC_LAZY_LOAD_DYLIB &&
                dependency->load_command != XB_MACHO_LC_LOAD_UPWARD_DYLIB)
                return 0;
            if (dependency->state == XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED) {
                if (dependency->resolved_image_index >= discovery->image_count ||
                    dependency->resolved_image_index == i ||
                    (i != 0u && dependency->resolved_image_index == 0u) ||
                    xb_mapping_edge_count_for(
                        discovery, (uint32_t)i,
                        dependency->resolved_image_index) != 1)
                    return 0;
                ++resolved_count;
            } else if (dependency->state ==
                           XB_MACHO_RUNTIME_DEPENDENCY_MISSING_WEAK) {
                if (dependency->load_command != XB_MACHO_LC_LOAD_WEAK_DYLIB ||
                    dependency->resolved_image_index !=
                        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE)
                    return 0;
            } else if (dependency->state ==
                           XB_MACHO_RUNTIME_DEPENDENCY_DEFERRED_LAZY) {
                if (dependency->load_command != XB_MACHO_LC_LAZY_LOAD_DYLIB ||
                    dependency->resolved_image_index !=
                        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE)
                    return 0;
            } else {
                return 0;
            }
        }
    }

    if (resolved_count != discovery->edge_count) return 0;
    for (i = 0u; i < discovery->edge_count; ++i) {
        uint32_t dependent = discovery->edges[i].dependent_index;
        uint32_t dependency = discovery->edges[i].dependency_index;
        if ((size_t)dependent >= discovery->image_count ||
            (size_t)dependency >= discovery->image_count ||
            dependent == dependency ||
            (dependent != 0u && dependency == 0u))
            return 0;
        for (j = 0u; j < i; ++j) {
            if (discovery->edges[j].dependent_index == dependent &&
                discovery->edges[j].dependency_index == dependency)
                return 0;
        }
    }
    return 1;
}

static int xb_mapping_metadata_matches(
    const xb_macho_runtime_discovered_image *expected,
    const uint8_t *file_bytes,
    size_t file_size) {
    xb_dylib_dependency dependencies[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    char runpaths[XB_DYLIB_METADATA_MAX_RPATHS]
                 [XB_DYLIB_METADATA_NAME_CAPACITY];
    size_t metadata_count = 0u;
    size_t runpath_count = 0u;
    size_t identity_count = 0u;
    size_t dependency_index = 0u;
    size_t i;

    if (xb_macho_inspect_dylib_metadata(
            file_bytes, file_size, dependencies,
            XB_DYLIB_METADATA_MAX_DEPENDENCIES, &metadata_count) !=
        XB_DYLIB_METADATA_OK)
        return 0;
    if (xb_macho_inspect_rpaths(
            file_bytes, file_size, runpaths,
            XB_DYLIB_METADATA_MAX_RPATHS, &runpath_count) !=
        XB_DYLIB_METADATA_OK)
        return 0;

    for (i = 0u; i < metadata_count; ++i) {
        if (dependencies[i].command == XB_MACHO_LC_ID_DYLIB) {
            if (++identity_count != 1u ||
                strcmp(dependencies[i].install_name,
                       expected->install_name) != 0)
                return 0;
        } else {
            const xb_macho_runtime_discovered_dependency *expected_dependency;
            if (dependency_index >= expected->dependency_count)
                return 0;
            expected_dependency = &expected->dependencies[dependency_index];
            if (dependencies[i].command !=
                    expected_dependency->load_command ||
                strcmp(dependencies[i].install_name,
                       expected_dependency->install_name) != 0)
                return 0;
            ++dependency_index;
        }
    }

    if (identity_count != 1u ||
        dependency_index != expected->dependency_count ||
        runpath_count != expected->runpath_count)
        return 0;
    for (i = 0u; i < runpath_count; ++i) {
        if (strcmp(runpaths[i], expected->runpaths[i]) != 0)
            return 0;
    }
    return 1;
}

static void xb_mapping_free_file_buffers(
    xb_macho_runtime_dependency_mapping_result *result) {
    size_t i;
    for (i = 0u; i < result->image_count; ++i) {
        xb_macho_dylib_runtime_image *runtime_image =
            &result->images[i].runtime_image;
        if (runtime_image->file_bytes != NULL) {
            xb_macho_free_file_slice((uint8_t *)runtime_image->file_bytes);
            runtime_image->file_bytes = NULL;
            runtime_image->file_size = 0u;
        }
    }
}

static void xb_mapping_copy_result_and_rebase_handles(
    const xb_macho_runtime_dependency_mapping_result *staged,
    xb_macho_runtime_dependency_mapping_result *output) {
    size_t i;
    *output = *staged;
    for (i = 0u; i < output->image_count; ++i) {
        if (output->transaction.images[i].image_handle != NULL) {
            output->transaction.images[i].image_handle =
                &output->images[i].runtime_image.mapped_image;
        }
    }
}

xb_macho_runtime_dependency_mapping_status
xb_macho_map_discovered_dylib_images_with_import_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_import_bridge_registry *bridge_registry,
    xb_macho_runtime_dependency_mapping_result *out_result,
    xb_macho_runtime_dependency_mapping_diagnostic *diagnostic) {
    xb_macho_runtime_dependency_mapping_result *staged;
    xb_macho_runtime_image_spec specs
        [XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES];
    xb_macho_classic_binding_image binding_images
        [XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES];
    xb_macho_classic_binding_context binding_context;
    xb_dyld_graph_edge edges[XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES *
                             XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES];
    size_t image_count;
    size_t edge_count = 0u;
    size_t total_file_bytes = 0u;
    size_t i;

    xb_mapping_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_INVALID_ARGUMENT,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);

    if (discovery == NULL || out_result == NULL)
        return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_INVALID_ARGUMENT;
    if (xb_macho_validate_import_bridge_registry(bridge_registry) !=
        XB_MACHO_IMPORT_BRIDGE_OK)
        return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_INVALID_ARGUMENT;
    if (!xb_mapping_validate_discovery(discovery))
        return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY;
    if (discovery->image_count > 1u &&
        discovery->image_count - 1u >
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES)
        return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CAPACITY_EXCEEDED;

    image_count = discovery->image_count - 1u;
    if (image_count != 0u) {
        for (i = 0u; i < discovery->image_count; ++i) {
            if (discovery->images[i].cpu_type !=
                XB_MACHO_CPU_TYPE_X86_64) {
                xb_mapping_set_diagnostic(
                    diagnostic,
                    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_UNSUPPORTED_ARCHITECTURE,
                    (uint32_t)i,
                    XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
                return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_UNSUPPORTED_ARCHITECTURE;
            }
        }
    }
    staged = (xb_macho_runtime_dependency_mapping_result *)calloc(
        1u, sizeof(*staged));
    if (staged == NULL)
        return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CAPACITY_EXCEEDED;
    staged->image_count = image_count;

    if (image_count == 0u) {
        staged->transaction.status = XB_MACHO_RUNTIME_OK;
        staged->transaction.cause_status = XB_MACHO_RUNTIME_OK;
        xb_mapping_copy_result_and_rebase_handles(staged, out_result);
        free(staged);
        xb_mapping_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK,
            XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
            XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
        return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK;
    }

    for (i = 0u; i < image_count; ++i) {
        size_t discovery_index = i + 1u;
        const xb_macho_runtime_discovered_image *discovered =
            &discovery->images[discovery_index];
        xb_macho_runtime_dependency_mapping_image *mapped =
            &staged->images[i];
        uint8_t *slice_bytes = NULL;
        size_t slice_size = 0u;
        xb_macho_file_reader_status reader_status;
        xb_macho_dylib_map_status mapper_status;

        if (!xb_mapping_valid_name(discovered->install_name,
                sizeof(discovered->install_name))) {
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY;
        }

        mapped->discovery_image_index = (uint32_t)discovery_index;
        reader_status = xb_macho_read_file_slice_for_arch(
            XB_MACHO_CPU_TYPE_X86_64, discovered->host_path,
            &slice_bytes, &slice_size);
        if (reader_status != XB_MACHO_FILE_READER_OK) {
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_FILE_READ_FAILED,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            if (diagnostic != NULL)
                diagnostic->file_reader_status = reader_status;
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_FILE_READ_FAILED;
        }

        if ((uint64_t)slice_size != discovered->selected_slice_size) {
            xb_macho_free_file_slice(slice_bytes);
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH;
        }
        if (slice_size > XB_MACHO_DYLIB_MAPPING_FILE_LIMIT ||
            slice_size > XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_TOTAL_BYTES -
                         total_file_bytes) {
            xb_macho_free_file_slice(slice_bytes);
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CAPACITY_EXCEEDED,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CAPACITY_EXCEEDED;
        }
        total_file_bytes += slice_size;

        if (!xb_mapping_metadata_matches(
                discovered, slice_bytes, slice_size)) {
            xb_macho_free_file_slice(slice_bytes);
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH;
        }

        mapper_status = xb_macho_dylib_runtime_image_prepare(
            &mapped->runtime_image, slice_bytes, slice_size);
        if (mapper_status != XB_MACHO_DYLIB_MAP_OK) {
            xb_macho_free_file_slice(slice_bytes);
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAPPER_REJECTED,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            if (diagnostic != NULL) diagnostic->mapper_status = mapper_status;
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAPPER_REJECTED;
        }
        if (strcmp(mapped->runtime_image.validated_plan.install_name,
                   discovered->install_name) != 0) {
            xb_macho_free_file_slice(slice_bytes);
            mapped->runtime_image.file_bytes = NULL;
            mapped->runtime_image.file_size = 0u;
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH,
                (uint32_t)discovery_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH;
        }
        specs[i].install_name = discovered->install_name;
        specs[i].user_context = &mapped->runtime_image;
        staged->discovery_image_indices[i] = (uint32_t)discovery_index;
    }

    for (i = 0u; i < discovery->edge_count; ++i) {
        uint32_t dependent = discovery->edges[i].dependent_index;
        uint32_t dependency = discovery->edges[i].dependency_index;
        if (dependent == 0u) continue;
        if (dependency == 0u ||
            (size_t)dependent >= discovery->image_count ||
            (size_t)dependency >= discovery->image_count ||
            edge_count >= sizeof(edges) / sizeof(edges[0])) {
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY,
                dependent, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            xb_mapping_free_file_buffers(staged);
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY;
        }
        edges[edge_count].dependent_index = dependent - 1u;
        edges[edge_count].dependency_index = dependency - 1u;
        ++edge_count;
    }
    staged->edge_count = edge_count;

    for (i = 0u; i < image_count; ++i) {
        size_t discovery_index = i + 1u;
        binding_images[i].discovery_image_index = (uint32_t)discovery_index;
        binding_images[i].discovery_image = &discovery->images[discovery_index];
        binding_images[i].runtime_image =
            &staged->images[i].runtime_image;
    }
    binding_context.images = binding_images;
    binding_context.image_count = image_count;
    binding_context.bridge_registry = bridge_registry;

    {
        const xb_macho_runtime_ops *ops =
            xb_macho_dylib_runtime_adapter_ops();
        xb_macho_runtime_status transaction_status =
            xb_macho_run_load_transaction(
                specs, image_count, edges, edge_count,
                ops, &binding_context, &staged->transaction);

        if (transaction_status != XB_MACHO_RUNTIME_OK) {
            xb_mapping_free_file_buffers(staged);
            if (staged->transaction.mapped_after_return_count != 0u) {
                xb_mapping_copy_result_and_rebase_handles(staged, out_result);
                xb_mapping_set_diagnostic(
                    diagnostic,
                    XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CLEANUP_PENDING,
                    staged->transaction.failed_image_index,
                    XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
                if (diagnostic != NULL)
                    diagnostic->transaction_status = transaction_status;
                free(staged);
                return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CLEANUP_PENDING;
            }
            xb_mapping_set_diagnostic(
                diagnostic,
                XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_TRANSACTION_FAILED,
                staged->transaction.failed_image_index,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            if (diagnostic != NULL)
                diagnostic->transaction_status = transaction_status;
            free(staged);
            return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_TRANSACTION_FAILED;
        }
    }

    xb_mapping_copy_result_and_rebase_handles(staged, out_result);
    xb_mapping_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
    free(staged);
    return XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK;
}

xb_macho_runtime_dependency_mapping_status
xb_macho_map_discovered_dylib_images(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_runtime_dependency_mapping_result *out_result,
    xb_macho_runtime_dependency_mapping_diagnostic *diagnostic) {
    return xb_macho_map_discovered_dylib_images_with_import_bridges(
        discovery, NULL, out_result, diagnostic);
}

int xb_macho_release_discovered_dylib_images(
    xb_macho_runtime_dependency_mapping_result *result) {
    size_t i;
    int released_all = 1;

    if (result == NULL ||
        result->image_count >
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAX_IMAGES)
        return 0;

    for (i = 0u; i < result->image_count; ++i) {
        xb_macho_runtime_dependency_mapping_image *image =
            &result->images[i];
        xb_macho_dylib_runtime_image *runtime_image = &image->runtime_image;

        if (runtime_image->file_bytes != NULL) {
            xb_macho_free_file_slice((uint8_t *)runtime_image->file_bytes);
            runtime_image->file_bytes = NULL;
            runtime_image->file_size = 0u;
        }
        if (!xb_macho_dylib_runtime_image_release(runtime_image)) {
            released_all = 0;
        } else {
            result->transaction.images[i].image_handle = NULL;
            result->transaction.images[i].mapped = 0u;
            result->transaction.images[i].bound = 0u;
        }
    }

    if (released_all) memset(result, 0, sizeof(*result));
    return released_all;
}

const char *xb_macho_runtime_dependency_mapping_status_name(
    xb_macho_runtime_dependency_mapping_status status) {
    switch (status) {
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK: return "ok";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_INVALID_ARGUMENT:
        return "invalid_argument";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_UNSUPPORTED_ARCHITECTURE:
        return "unsupported_architecture";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MALFORMED_DISCOVERY:
        return "malformed_discovery";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CAPACITY_EXCEEDED:
        return "capacity_exceeded";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_FILE_READ_FAILED:
        return "file_read_failed";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_METADATA_MISMATCH:
        return "metadata_mismatch";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_MAPPER_REJECTED:
        return "mapper_rejected";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_TRANSACTION_FAILED:
        return "transaction_failed";
    case XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CLEANUP_PENDING:
        return "cleanup_pending";
    default: return "unknown";
    }
}
