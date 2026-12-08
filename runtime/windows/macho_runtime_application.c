#include "macho_runtime_application.h"

#include <string.h>

#include "macho_dylib_metadata.h"
#include "macho_file_reader.h"

#define XB_MACHO_RUNTIME_APPLICATION_ROOT_FILE_LIMIT (64u * 1024u * 1024u)

static int xb_application_valid_name(const char *name, size_t capacity) {
    size_t i;
    if (name == NULL) return 0;
    for (i = 0u; i < capacity; ++i) {
        if (name[i] == '\0') return i != 0u;
    }
    return 0;
}

static void xb_application_set_diagnostic(
    xb_macho_runtime_application_diagnostic *diagnostic,
    xb_macho_runtime_application_status status) {
    if (diagnostic == NULL) return;
    memset(diagnostic, 0, sizeof(*diagnostic));
    diagnostic->status = status;
}

static xb_macho_runtime_application_status
xb_application_validate_discovery(
    const xb_macho_runtime_discovery_result *discovery) {
    const xb_macho_runtime_discovered_image *root;
    size_t i, j;

    if (discovery == NULL || discovery->image_count == 0u ||
        discovery->image_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES ||
        discovery->edge_count > XB_MACHO_RUNTIME_DISCOVERY_MAX_EDGES ||
        discovery->order_count != discovery->image_count)
        return XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY;

    root = &discovery->images[0];
    if (root->is_root == 0u ||
        !xb_application_valid_name(
            root->macho_path, sizeof(root->macho_path)) ||
        !xb_application_valid_name(
            root->host_path, sizeof(root->host_path)) ||
        root->dependency_count > XB_DYLIB_METADATA_MAX_DEPENDENCIES ||
        root->runpath_count > XB_DYLIB_METADATA_MAX_RPATHS ||
        root->selected_slice_size == 0u ||
        root->selected_slice_size > XB_MACHO_RUNTIME_APPLICATION_ROOT_FILE_LIMIT)
        return XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY;
    if (root->cpu_type != XB_MACHO_CPU_TYPE_X86_64)
        return XB_MACHO_RUNTIME_APPLICATION_UNSUPPORTED_ARCHITECTURE;

    for (i = 0u; i < root->dependency_count; ++i) {
        if (!xb_application_valid_name(
                root->dependencies[i].install_name,
                sizeof(root->dependencies[i].install_name)))
            return XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY;
    }
    for (i = 0u; i < root->runpath_count; ++i) {
        if (!xb_application_valid_name(
                root->runpaths[i], sizeof(root->runpaths[i])))
            return XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY;
    }

    for (i = 1u; i < discovery->image_count; ++i) {
        const xb_macho_runtime_discovered_image *image =
            &discovery->images[i];
        if (image->is_root != 0u ||
            !xb_application_valid_name(
                image->macho_path, sizeof(image->macho_path)) ||
            !xb_application_valid_name(
                image->host_path, sizeof(image->host_path)) ||
            !xb_application_valid_name(
                image->install_name, sizeof(image->install_name)) ||
            image->dependency_count > XB_DYLIB_METADATA_MAX_DEPENDENCIES ||
            image->runpath_count > XB_DYLIB_METADATA_MAX_RPATHS)
            return XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY;
        if (image->cpu_type != XB_MACHO_CPU_TYPE_X86_64)
            return XB_MACHO_RUNTIME_APPLICATION_UNSUPPORTED_ARCHITECTURE;
        for (j = 0u; j < image->dependency_count; ++j) {
            if (!xb_application_valid_name(
                    image->dependencies[j].install_name,
                    sizeof(image->dependencies[j].install_name)))
                return XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY;
        }
    }
    return XB_MACHO_RUNTIME_APPLICATION_OK;
}

static int xb_application_root_metadata_matches(
    const xb_macho_runtime_discovered_image *expected,
    const uint8_t *file_bytes,
    size_t file_size,
    xb_dylib_metadata_status *out_status) {
    xb_dylib_dependency dependencies[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    char runpaths[XB_DYLIB_METADATA_MAX_RPATHS]
                 [XB_DYLIB_METADATA_NAME_CAPACITY];
    size_t dependency_count = 0u, runpath_count = 0u;
    size_t dependency_index = 0u, i;
    xb_dylib_metadata_status status;

    if (out_status != NULL) *out_status = XB_DYLIB_METADATA_INVALID_ARGUMENT;
    status = xb_macho_inspect_dylib_metadata(
        file_bytes, file_size, dependencies,
        XB_DYLIB_METADATA_MAX_DEPENDENCIES, &dependency_count);
    if (status != XB_DYLIB_METADATA_OK) {
        if (out_status != NULL) *out_status = status;
        return 0;
    }
    status = xb_macho_inspect_rpaths(
        file_bytes, file_size, runpaths,
        XB_DYLIB_METADATA_MAX_RPATHS, &runpath_count);
    if (status != XB_DYLIB_METADATA_OK) {
        if (out_status != NULL) *out_status = status;
        return 0;
    }

    for (i = 0u; i < dependency_count; ++i) {
        if (dependencies[i].command == XB_MACHO_LC_ID_DYLIB ||
            dependency_index >= expected->dependency_count) {
            if (out_status != NULL) *out_status = XB_DYLIB_METADATA_MALFORMED;
            return 0;
        }
        if (dependencies[i].command !=
                expected->dependencies[dependency_index].load_command ||
            strcmp(dependencies[i].install_name,
                   expected->dependencies[dependency_index].install_name) != 0) {
            if (out_status != NULL) *out_status = XB_DYLIB_METADATA_MALFORMED;
            return 0;
        }
        ++dependency_index;
    }

    if (dependency_index != expected->dependency_count ||
        runpath_count != expected->runpath_count) {
        if (out_status != NULL) *out_status = XB_DYLIB_METADATA_MALFORMED;
        return 0;
    }
    for (i = 0u; i < runpath_count; ++i) {
        if (strcmp(runpaths[i], expected->runpaths[i]) != 0) {
            if (out_status != NULL) *out_status = XB_DYLIB_METADATA_MALFORMED;
            return 0;
        }
    }

    if (out_status != NULL) *out_status = XB_DYLIB_METADATA_OK;
    return 1;
}

static void xb_application_rebase_transaction_handles(
    xb_macho_runtime_application_result *result) {
    size_t i;
    if (result == NULL) return;
    for (i = 0u; i < result->dylibs.image_count; ++i) {
        if (result->dylibs.transaction.images[i].image_handle != NULL) {
            result->dylibs.transaction.images[i].image_handle =
                &result->dylibs.images[i].runtime_image.mapped_image;
        }
    }
}

static void xb_application_commit_result(
    const xb_macho_runtime_application_result *staged,
    xb_macho_runtime_application_result *output) {
    if (staged == NULL || output == NULL) return;
    *output = *staged;
    xb_application_rebase_transaction_handles(output);
}

static void xb_application_release_root_file(
    xb_macho_runtime_application_result *result) {
    if (result == NULL || result->root_file_bytes == NULL) return;
    xb_macho_free_file_slice(result->root_file_bytes);
    result->root_file_bytes = NULL;
    result->root_file_size = 0u;
}

xb_macho_runtime_application_status
xb_macho_map_discovered_application_with_import_bridges(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_import_bridge_registry *bridge_registry,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic) {
    xb_macho_runtime_application_result staged;
    const xb_macho_runtime_discovered_image *root;
    uint8_t *root_bytes = NULL;
    size_t root_size = 0u;
    xb_macho_file_reader_status reader_status;
    xb_dylib_metadata_status metadata_status = XB_DYLIB_METADATA_OK;
    xb_macho_runtime_application_status validation_status;
    xb_macho_status root_status;
    xb_macho_runtime_dependency_mapping_status dependency_status;
    xb_macho_root_bind_status root_bind_status;

    xb_application_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT);
    if (discovery == NULL || out_result == NULL ||
        out_result->root_image.allocation != NULL ||
        out_result->dylibs.image_count != 0u ||
        out_result->root_file_bytes != NULL ||
        out_result->root_file_size != 0u)
        return XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT;
    if (xb_macho_validate_import_bridge_registry(bridge_registry) !=
        XB_MACHO_IMPORT_BRIDGE_OK)
        return XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT;
    validation_status = xb_application_validate_discovery(discovery);
    if (validation_status != XB_MACHO_RUNTIME_APPLICATION_OK) {
        xb_application_set_diagnostic(diagnostic, validation_status);
        return validation_status;
    }

    memset(&staged, 0, sizeof(staged));
    root = &discovery->images[0];

    reader_status = xb_macho_read_file_slice_for_arch(
        XB_MACHO_CPU_TYPE_X86_64, root->host_path,
        &root_bytes, &root_size);
    if (reader_status != XB_MACHO_FILE_READER_OK) {
        xb_application_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_APPLICATION_ROOT_FILE_READ_FAILED);
        if (diagnostic != NULL)
            diagnostic->file_reader_status = reader_status;
        return XB_MACHO_RUNTIME_APPLICATION_ROOT_FILE_READ_FAILED;
    }

    if ((uint64_t)root_size != root->selected_slice_size ||
        !xb_application_root_metadata_matches(
            root, root_bytes, root_size, &metadata_status)) {
        if ((uint64_t)root_size != root->selected_slice_size)
            metadata_status = XB_DYLIB_METADATA_MALFORMED;
        xb_macho_free_file_slice(root_bytes);
        if (diagnostic != NULL)
            diagnostic->metadata_status = metadata_status;
        xb_application_set_diagnostic(
            diagnostic,
            XB_MACHO_RUNTIME_APPLICATION_ROOT_METADATA_MISMATCH);
        if (diagnostic != NULL)
            diagnostic->metadata_status = metadata_status;
        return XB_MACHO_RUNTIME_APPLICATION_ROOT_METADATA_MISMATCH;
    }

    root_status = xb_macho_load_image(
        root_bytes, root_size, &staged.root_image);
    if (root_status != XB_MACHO_OK) {
        xb_macho_free_file_slice(root_bytes);
        root_bytes = NULL;
        if (staged.root_image.allocation != NULL &&
            !xb_macho_release_image(&staged.root_image)) {
            xb_application_commit_result(&staged, out_result);
            xb_application_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING);
            if (diagnostic != NULL)
                diagnostic->root_loader_status = root_status;
            return XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING;
        }
        xb_application_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_APPLICATION_ROOT_MAPPER_REJECTED);
        if (diagnostic != NULL)
            diagnostic->root_loader_status = root_status;
        return XB_MACHO_RUNTIME_APPLICATION_ROOT_MAPPER_REJECTED;
    }
    staged.root_file_bytes = root_bytes;
    staged.root_file_size = root_size;
    root_bytes = NULL;

    dependency_status = xb_macho_map_discovered_dylib_images(
        discovery, &staged.dylibs, NULL);
    if (dependency_status != XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_OK) {
        if (dependency_status ==
            XB_MACHO_RUNTIME_DEPENDENCY_MAPPING_CLEANUP_PENDING) {
            xb_application_commit_result(&staged, out_result);
            xb_application_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING);
            if (diagnostic != NULL)
                diagnostic->dependency_mapping_status = dependency_status;
            return XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING;
        }

        if (!xb_macho_release_image(&staged.root_image)) {
            xb_application_commit_result(&staged, out_result);
            xb_application_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING);
            if (diagnostic != NULL)
                diagnostic->dependency_mapping_status = dependency_status;
            return XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING;
        }
        xb_application_release_root_file(&staged);
        xb_application_set_diagnostic(
            diagnostic,
            XB_MACHO_RUNTIME_APPLICATION_DEPENDENCY_MAPPING_FAILED);
        if (diagnostic != NULL)
            diagnostic->dependency_mapping_status = dependency_status;
        return XB_MACHO_RUNTIME_APPLICATION_DEPENDENCY_MAPPING_FAILED;
    }

    if (staged.dylibs.transaction.status != XB_MACHO_RUNTIME_OK ||
        staged.dylibs.transaction.bound_count != staged.dylibs.image_count) {
        int dependencies_released =
            xb_macho_release_discovered_dylib_images(&staged.dylibs);
        int root_released = xb_macho_release_image(&staged.root_image);
        if (!dependencies_released || !root_released) {
            xb_application_commit_result(&staged, out_result);
            xb_application_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING);
            return XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING;
        }
        xb_application_release_root_file(&staged);
        xb_application_set_diagnostic(
            diagnostic,
            XB_MACHO_RUNTIME_APPLICATION_DEPENDENCY_MAPPING_FAILED);
        return XB_MACHO_RUNTIME_APPLICATION_DEPENDENCY_MAPPING_FAILED;
    }

    root_bind_status = xb_macho_bind_root_classic_imports_with_bridges(
        discovery, &staged.root_image, &staged.dylibs, bridge_registry);
    if (root_bind_status == XB_MACHO_ROOT_BIND_OK) {
        root_bind_status = xb_macho_bind_root_chained_imports_with_bridges(
            discovery, &staged.root_image,
            staged.root_file_bytes, staged.root_file_size,
            &staged.dylibs, bridge_registry);
    }
    if (root_bind_status != XB_MACHO_ROOT_BIND_OK) {
        int dependencies_released =
            xb_macho_release_discovered_dylib_images(&staged.dylibs);
        int root_released = xb_macho_release_image(&staged.root_image);
        if (!dependencies_released || !root_released) {
            xb_application_commit_result(&staged, out_result);
            xb_application_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING);
            if (diagnostic != NULL)
                diagnostic->root_bind_status = root_bind_status;
            return XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING;
        }
        xb_application_release_root_file(&staged);
        xb_application_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_APPLICATION_ROOT_BIND_FAILED);
        if (diagnostic != NULL)
            diagnostic->root_bind_status = root_bind_status;
        return XB_MACHO_RUNTIME_APPLICATION_ROOT_BIND_FAILED;
    }

    xb_application_commit_result(&staged, out_result);
    xb_application_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_APPLICATION_OK);
    if (diagnostic != NULL)
        diagnostic->root_bind_status = XB_MACHO_ROOT_BIND_OK;
    return XB_MACHO_RUNTIME_APPLICATION_OK;
}

xb_macho_runtime_application_status xb_macho_map_discovered_application(
    const xb_macho_runtime_discovery_result *discovery,
    xb_macho_runtime_application_result *out_result,
    xb_macho_runtime_application_diagnostic *diagnostic) {
    return xb_macho_map_discovered_application_with_import_bridges(
        discovery, NULL, out_result, diagnostic);
}

int xb_macho_release_discovered_application(
    xb_macho_runtime_application_result *result) {
    int dylibs_released, root_released;
    if (result == NULL) return 0;

    dylibs_released =
        xb_macho_release_discovered_dylib_images(&result->dylibs);
    root_released = xb_macho_release_image(&result->root_image);
    if (dylibs_released && root_released) {
        xb_application_release_root_file(result);
        memset(result, 0, sizeof(*result));
        return 1;
    }
    return 0;
}

const char *xb_macho_runtime_application_status_name(
    xb_macho_runtime_application_status status) {
    switch (status) {
    case XB_MACHO_RUNTIME_APPLICATION_OK: return "ok";
    case XB_MACHO_RUNTIME_APPLICATION_INVALID_ARGUMENT:
        return "invalid_argument";
    case XB_MACHO_RUNTIME_APPLICATION_MALFORMED_DISCOVERY:
        return "malformed_discovery";
    case XB_MACHO_RUNTIME_APPLICATION_UNSUPPORTED_ARCHITECTURE:
        return "unsupported_architecture";
    case XB_MACHO_RUNTIME_APPLICATION_ROOT_FILE_READ_FAILED:
        return "root_file_read_failed";
    case XB_MACHO_RUNTIME_APPLICATION_ROOT_METADATA_MISMATCH:
        return "root_metadata_mismatch";
    case XB_MACHO_RUNTIME_APPLICATION_ROOT_MAPPER_REJECTED:
        return "root_mapper_rejected";
    case XB_MACHO_RUNTIME_APPLICATION_ROOT_BIND_FAILED:
        return "root_bind_failed";
    case XB_MACHO_RUNTIME_APPLICATION_DEPENDENCY_MAPPING_FAILED:
        return "dependency_mapping_failed";
    case XB_MACHO_RUNTIME_APPLICATION_CLEANUP_PENDING:
        return "cleanup_pending";
    default: return "unknown";
    }
}
