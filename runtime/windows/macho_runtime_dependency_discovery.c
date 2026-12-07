#include "macho_runtime_dependency_discovery.h"

#include <stdlib.h>
#include <string.h>

static int xb_discovery_copy(
    char *destination,
    size_t capacity,
    const char *source) {
    size_t length = 0u;

    if (destination == NULL || capacity == 0u || source == NULL) return 0;
    while (length < capacity && source[length] != '\0') ++length;
    if (length == 0u || length >= capacity) return 0;
    memcpy(destination, source, length + 1u);
    return 1;
}

static int xb_discovery_path_equal(const char *left, const char *right) {
    size_t i = 0u;
    if (left == NULL || right == NULL) return 0;
    while (left[i] != '\0' && right[i] != '\0') {
        unsigned char a = (unsigned char)left[i];
        unsigned char b = (unsigned char)right[i];
        if (a >= (unsigned char)'A' && a <= (unsigned char)'Z')
            a = (unsigned char)(a + (unsigned char)('a' - 'A'));
        if (b >= (unsigned char)'A' && b <= (unsigned char)'Z')
            b = (unsigned char)(b + (unsigned char)('a' - 'A'));
        if (a != b) return 0;
        ++i;
    }
    return left[i] == '\0' && right[i] == '\0';
}

/*
 * Canonicalize an absolute POSIX path before namespace translation. Dot
 * segments are removed; a parent segment that would escape '/' is rejected.
 */
static xb_macho_namespace_status xb_discovery_normalize_path(
    const char *input,
    char output[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY]) {
    size_t length = 0u;
    size_t used = 1u;
    size_t segment_count = 0u;
    size_t segment_starts[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY / 2u];
    size_t cursor = 0u;

    if (input == NULL || output == NULL)
        return XB_MACHO_NAMESPACE_INVALID_ARGUMENT;
    while (length < XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY &&
           input[length] != '\0')
        ++length;
    if (length == 0u ||
        length >= XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY ||
        input[0] != '/')
        return XB_MACHO_NAMESPACE_MALFORMED_MAPPING;
    output[0] = '/';
    output[1] = '\0';

    while (cursor < length) {
        size_t start;
        size_t segment_length;

        while (cursor < length && input[cursor] == '/') ++cursor;
        if (cursor == length) break;
        start = cursor;
        while (cursor < length && input[cursor] != '/') {
            if (input[cursor] == '\\')
                return XB_MACHO_NAMESPACE_MALFORMED_MAPPING;
            ++cursor;
        }
        segment_length = cursor - start;
        if (segment_length == 1u && input[start] == '.') continue;
        if (segment_length == 2u && input[start] == '.' &&
            input[start + 1u] == '.') {
            if (segment_count == 0u)
                return XB_MACHO_NAMESPACE_PATH_TRAVERSAL;
            {
                size_t removed_index = segment_count - 1u;
                --segment_count;
                used = segment_count == 0u
                    ? 1u
                    : segment_starts[removed_index] - 1u;
                output[used] = '\0';
            }
            continue;
        }

        if (segment_count >=
            XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY / 2u)
            return XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED;
        if (used > 1u) {
            output[used] = '/';
            ++used;
        }
        segment_starts[segment_count] = used;
        if (segment_length >=
            XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY - used)
            return XB_MACHO_NAMESPACE_CAPACITY_EXCEEDED;
        memcpy(output + used, input + start, segment_length);
        used += segment_length;
        output[used] = '\0';
        ++segment_count;
    }
    return XB_MACHO_NAMESPACE_OK;
}

static void xb_discovery_set_diagnostic(
    xb_macho_runtime_discovery_diagnostic *diagnostic,
    xb_macho_runtime_discovery_status status,
    uint32_t image_index,
    uint32_t dependency_index) {
    if (diagnostic == NULL) return;
    memset(diagnostic, 0, sizeof(*diagnostic));
    diagnostic->status = status;
    diagnostic->failed_image_index = image_index;
    diagnostic->failed_dependency_index = dependency_index;
}

static xb_macho_runtime_discovery_status xb_discovery_read_image(
    xb_macho_runtime_discovery_result *result,
    uint32_t image_index,
    const char *macho_path,
    const char *host_path,
    uint32_t cpu_type,
    int is_root,
    xb_macho_runtime_discovery_diagnostic *diagnostic) {
    xb_dylib_dependency metadata[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    char runpaths[XB_DYLIB_METADATA_MAX_RPATHS]
                 [XB_DYLIB_METADATA_NAME_CAPACITY];
    xb_macho_runtime_discovered_image *image;
    xb_macho_file_reader_status reader_status;
    size_t metadata_count = 0u;
    size_t runpath_count = 0u;
    size_t identity_count = 0u;
    size_t i;

    if (result == NULL || (size_t)image_index >=
        XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES)
        return XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT;

    image = &result->images[image_index];
    memset(image, 0, sizeof(*image));
    if (!xb_discovery_copy(image->macho_path, sizeof(image->macho_path),
                           macho_path) ||
        !xb_discovery_copy(image->host_path, sizeof(image->host_path),
                           host_path)) {
        xb_discovery_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT,
            image_index, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
        return XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT;
    }

    reader_status = xb_macho_read_file_metadata_for_arch(
        cpu_type, host_path,
        metadata, XB_DYLIB_METADATA_MAX_DEPENDENCIES, &metadata_count,
        runpaths, XB_DYLIB_METADATA_MAX_RPATHS, &runpath_count,
        &image->selected_slice_offset, &image->selected_slice_size);
    if (reader_status != XB_MACHO_FILE_READER_OK) {
        xb_discovery_set_diagnostic(
            diagnostic,
            is_root ? XB_MACHO_RUNTIME_DISCOVERY_ROOT_METADATA_FAILED
                    : XB_MACHO_RUNTIME_DISCOVERY_IMAGE_METADATA_FAILED,
            image_index, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
        if (diagnostic != NULL)
            diagnostic->file_reader_status = reader_status;
        return is_root ? XB_MACHO_RUNTIME_DISCOVERY_ROOT_METADATA_FAILED
                       : XB_MACHO_RUNTIME_DISCOVERY_IMAGE_METADATA_FAILED;
    }

    for (i = 0u; i < metadata_count; ++i) {
        if (metadata[i].command == XB_MACHO_LC_ID_DYLIB) {
            if (++identity_count > 1u) {
                xb_discovery_set_diagnostic(
                    diagnostic,
                    XB_MACHO_RUNTIME_DISCOVERY_DUPLICATE_IMAGE_ID,
                    image_index, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
                return XB_MACHO_RUNTIME_DISCOVERY_DUPLICATE_IMAGE_ID;
            }
            memcpy(image->install_name, metadata[i].install_name,
                   sizeof(image->install_name));
        } else {
            size_t dependency_index = image->dependency_count;
            xb_macho_runtime_discovered_dependency *dependency;
            if (dependency_index >= XB_DYLIB_METADATA_MAX_DEPENDENCIES) {
                xb_discovery_set_diagnostic(
                    diagnostic, XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
                    image_index, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
                return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
            }
            dependency = &image->dependencies[dependency_index];
            memcpy(dependency->install_name, metadata[i].install_name,
                   sizeof(dependency->install_name));
            dependency->load_command = metadata[i].command;
            dependency->resolved_image_index =
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE;
            dependency->state = XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED;
            ++image->dependency_count;
        }
    }

    if (!is_root && identity_count != 1u) {
        xb_discovery_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DISCOVERY_MISSING_IMAGE_ID,
            image_index, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
        return XB_MACHO_RUNTIME_DISCOVERY_MISSING_IMAGE_ID;
    }

    image->cpu_type = cpu_type;
    image->is_root = is_root ? 1u : 0u;
    image->runpath_count = runpath_count;
    for (i = 0u; i < runpath_count; ++i) {
        memcpy(image->runpaths[i], runpaths[i],
               sizeof(image->runpaths[i]));
    }
    return XB_MACHO_RUNTIME_DISCOVERY_OK;
}

static size_t xb_discovery_find_host_image(
    const xb_macho_runtime_discovery_result *result,
    const char *host_path) {
    size_t i;
    for (i = 0u; i < result->image_count; ++i) {
        if (xb_discovery_path_equal(result->images[i].host_path, host_path))
            return i;
    }
    return result->image_count;
}

static xb_macho_runtime_discovery_status xb_discovery_resolve_file(
    const xb_macho_runtime_discovery_options *options,
    const xb_macho_runtime_discovered_image *loader,
    const char *executable_macho_path,
    const char *dependency_name,
    char selected_macho_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY],
    char selected_host_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY],
    xb_macho_runtime_discovery_diagnostic *diagnostic,
    uint32_t image_index,
    uint32_t dependency_index) {
    const char *runpath_refs[XB_MACHO_PATH_MAX_RUNPATHS];
    xb_macho_path_context path_context;
    xb_macho_path_candidate candidates[XB_MACHO_PATH_MAX_CANDIDATES];
    size_t candidate_count = 0u;
    size_t i;
    size_t mapped_candidate_count = 0u;
    xb_macho_path_status path_status;
    xb_macho_file_probe_fn probe;

    if (loader->runpath_count > XB_MACHO_PATH_MAX_RUNPATHS) {
        xb_discovery_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
            image_index, dependency_index);
        return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
    }
    for (i = 0u; i < loader->runpath_count; ++i)
        runpath_refs[i] = loader->runpaths[i];

    path_context.loader_image_path = loader->macho_path;
    path_context.executable_path = executable_macho_path;
    path_context.runpaths = loader->runpath_count == 0u ? NULL : runpath_refs;
    path_context.runpath_count = loader->runpath_count;
    path_status = xb_macho_resolve_dylib_path_candidates(
        dependency_name, &path_context, candidates,
        XB_MACHO_PATH_MAX_CANDIDATES, &candidate_count);
    if (path_status != XB_MACHO_PATH_OK) {
        xb_discovery_set_diagnostic(
            diagnostic,
            XB_MACHO_RUNTIME_DISCOVERY_PATH_CANDIDATES_FAILED,
            image_index, dependency_index);
        if (diagnostic != NULL) diagnostic->path_status = path_status;
        return XB_MACHO_RUNTIME_DISCOVERY_PATH_CANDIDATES_FAILED;
    }

    probe = options->file_probe == NULL
        ? xb_macho_windows_file_probe
        : options->file_probe;

    for (i = 0u; i < candidate_count; ++i) {
        char normalized_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
        char translated_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
        xb_macho_namespace_status namespace_status;
        xb_macho_file_probe_result probe_result;

        namespace_status = xb_discovery_normalize_path(
            candidates[i].path, normalized_path);
        if (namespace_status == XB_MACHO_NAMESPACE_PATH_TRAVERSAL) {
            xb_discovery_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL,
                image_index, dependency_index);
            if (diagnostic != NULL)
                diagnostic->namespace_status = namespace_status;
            return XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL;
        }
        if (namespace_status != XB_MACHO_NAMESPACE_OK) {
            xb_discovery_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED,
                image_index, dependency_index);
            if (diagnostic != NULL)
                diagnostic->namespace_status = namespace_status;
            return XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED;
        }

        namespace_status = xb_macho_translate_path(
            normalized_path, options->path_mappings,
            options->path_mapping_count, translated_path,
            sizeof(translated_path));
        if (namespace_status == XB_MACHO_NAMESPACE_UNMAPPED_PATH)
            continue;
        if (namespace_status != XB_MACHO_NAMESPACE_OK) {
            xb_discovery_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED,
                image_index, dependency_index);
            if (diagnostic != NULL)
                diagnostic->namespace_status = namespace_status;
            return XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED;
        }
        ++mapped_candidate_count;

        probe_result = probe(translated_path, options->file_probe_context);
        if (probe_result == XB_MACHO_FILE_FOUND) {
            if (!xb_discovery_copy(selected_macho_path,
                    XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY,
                    normalized_path) ||
                !xb_discovery_copy(selected_host_path,
                    XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY,
                    translated_path)) {
                xb_discovery_set_diagnostic(
                    diagnostic,
                    XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
                    image_index, dependency_index);
                return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
            }
            return XB_MACHO_RUNTIME_DISCOVERY_OK;
        }
        if (probe_result != XB_MACHO_FILE_NOT_FOUND) {
            xb_discovery_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_DISCOVERY_FILE_PROBE_FAILED,
                image_index, dependency_index);
            if (diagnostic != NULL)
                diagnostic->file_resolver_status =
                    XB_MACHO_FILE_RESOLVER_PROBE_FAILED;
            return XB_MACHO_RUNTIME_DISCOVERY_FILE_PROBE_FAILED;
        }
    }

    if (mapped_candidate_count == 0u) {
        xb_discovery_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED,
            image_index, dependency_index);
        if (diagnostic != NULL)
            diagnostic->namespace_status = XB_MACHO_NAMESPACE_UNMAPPED_PATH;
        return XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED;
    }

    xb_discovery_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_DISCOVERY_DEPENDENCY_NOT_FOUND,
        image_index, dependency_index);
    if (diagnostic != NULL)
        diagnostic->file_resolver_status = XB_MACHO_FILE_RESOLVER_NOT_FOUND;
    return XB_MACHO_RUNTIME_DISCOVERY_DEPENDENCY_NOT_FOUND;
}

static int xb_discovery_make_root_graph_name(
    xb_macho_runtime_discovery_result *result) {
    static const char prefix[] = "@xcodebridge-root-";
    size_t suffix;
    size_t i;

    if (result->images[0].install_name[0] != '\0') return 1;
    for (suffix = 0u; suffix < XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES;
         ++suffix) {
        char candidate[XB_DYLD_GRAPH_NAME_CAPACITY];
        size_t position = sizeof(prefix) - 1u;
        size_t value = suffix;
        char digits[16];
        size_t digit_count = 0u;
        int duplicate = 0;

        do {
            digits[digit_count++] = (char)('0' + (value % 10u));
            value /= 10u;
        } while (value != 0u && digit_count < sizeof(digits));

        memcpy(candidate, prefix, sizeof(prefix) - 1u);
        while (digit_count > 0u)
            candidate[position++] = digits[--digit_count];
        candidate[position] = '\0';

        for (i = 1u; i < result->image_count; ++i) {
            if (strcmp(result->images[i].install_name, candidate) == 0) {
                duplicate = 1;
                break;
            }
        }
        if (!duplicate) {
            memcpy(result->images[0].install_name, candidate,
                   position + 1u);
            return 1;
        }
    }
    return 0;
}

xb_macho_runtime_discovery_status xb_macho_discover_runtime_dependencies(
    const xb_macho_runtime_discovery_options *options,
    xb_macho_runtime_discovery_result *out_result,
    xb_macho_runtime_discovery_diagnostic *diagnostic) {
    xb_macho_runtime_discovery_result *staged;
    xb_dyld_graph_image graph_images[XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES];
    size_t image_index;
    char root_macho_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
    char executable_macho_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];

    xb_discovery_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);

    if (options == NULL || out_result == NULL ||
        options->root_macho_path == NULL || options->root_host_path == NULL ||
        options->path_mappings == NULL || options->path_mapping_count == 0u ||
        options->path_mapping_count > XB_MACHO_NAMESPACE_MAX_MAPPINGS ||
        (options->requested_cpu_type != XB_MACHO_CPU_TYPE_X86_64 &&
         options->requested_cpu_type != XB_MACHO_CPU_TYPE_ARM64))
        return XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT;

    {
        xb_macho_namespace_status normalize_status =
            xb_discovery_normalize_path(
                options->root_macho_path, root_macho_path);
        if (normalize_status != XB_MACHO_NAMESPACE_OK) {
            xb_discovery_set_diagnostic(
                diagnostic,
                normalize_status == XB_MACHO_NAMESPACE_PATH_TRAVERSAL
                    ? XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL
                    : XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            if (diagnostic != NULL)
                diagnostic->namespace_status = normalize_status;
            return normalize_status == XB_MACHO_NAMESPACE_PATH_TRAVERSAL
                ? XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL
                : XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT;
        }
        normalize_status = xb_discovery_normalize_path(
            options->executable_macho_path == NULL
                ? options->root_macho_path
                : options->executable_macho_path,
            executable_macho_path);
        if (normalize_status != XB_MACHO_NAMESPACE_OK) {
            xb_discovery_set_diagnostic(
                diagnostic,
                normalize_status == XB_MACHO_NAMESPACE_PATH_TRAVERSAL
                    ? XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL
                    : XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            if (diagnostic != NULL)
                diagnostic->namespace_status = normalize_status;
            return normalize_status == XB_MACHO_NAMESPACE_PATH_TRAVERSAL
                ? XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL
                : XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT;
        }
    }

    staged = (xb_macho_runtime_discovery_result *)calloc(1u, sizeof(*staged));
    if (staged == NULL) {
        xb_discovery_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
            XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
            XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
        return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
    }

    staged->image_count = 1u;
    {
        xb_macho_runtime_discovery_status read_status =
            xb_discovery_read_image(
                staged, 0u, root_macho_path, options->root_host_path,
                options->requested_cpu_type, 1, diagnostic);
        if (read_status != XB_MACHO_RUNTIME_DISCOVERY_OK) {
            free(staged);
            return read_status;
        }
    }

    image_index = 0u;
    while (image_index < staged->image_count) {
        size_t dependency_index;
        xb_macho_runtime_discovered_image *image =
            &staged->images[image_index];

        for (dependency_index = 0u;
             dependency_index < image->dependency_count;
             ++dependency_index) {
            xb_macho_runtime_discovered_dependency *dependency =
                &image->dependencies[dependency_index];
            char target_macho_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
            char target_host_path[XB_MACHO_RUNTIME_DISCOVERY_PATH_CAPACITY];
            xb_macho_runtime_discovery_status resolve_status;
            size_t target_index;

            if (dependency->load_command == XB_MACHO_LC_LAZY_LOAD_DYLIB) {
                dependency->state = XB_MACHO_RUNTIME_DEPENDENCY_DEFERRED_LAZY;
                ++staged->deferred_lazy_dependency_count;
                continue;
            }

            resolve_status = xb_discovery_resolve_file(
                options, image, executable_macho_path,
                dependency->install_name, target_macho_path,
                target_host_path, diagnostic,
                (uint32_t)image_index, (uint32_t)dependency_index);
            if (resolve_status ==
                    XB_MACHO_RUNTIME_DISCOVERY_DEPENDENCY_NOT_FOUND &&
                dependency->load_command == XB_MACHO_LC_LOAD_WEAK_DYLIB) {
                dependency->state =
                    XB_MACHO_RUNTIME_DEPENDENCY_MISSING_WEAK;
                ++staged->missing_weak_dependency_count;
                continue;
            }
            if (resolve_status != XB_MACHO_RUNTIME_DISCOVERY_OK) {
                free(staged);
                return resolve_status;
            }

            target_index = xb_discovery_find_host_image(
                staged, target_host_path);
            if (target_index == staged->image_count) {
                if (staged->image_count >=
                    XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES) {
                    xb_discovery_set_diagnostic(
                        diagnostic,
                        XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
                        (uint32_t)image_index,
                        (uint32_t)dependency_index);
                    free(staged);
                    return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
                }
                target_index = staged->image_count;
                ++staged->image_count;
                resolve_status = xb_discovery_read_image(
                    staged, (uint32_t)target_index,
                    target_macho_path, target_host_path,
                    options->requested_cpu_type, 0, diagnostic);
                if (resolve_status != XB_MACHO_RUNTIME_DISCOVERY_OK) {
                    free(staged);
                    return resolve_status;
                }
            }

            if (staged->edge_count >=
                XB_MACHO_RUNTIME_DISCOVERY_MAX_EDGES) {
                xb_discovery_set_diagnostic(
                    diagnostic, XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
                    (uint32_t)image_index,
                    (uint32_t)dependency_index);
                free(staged);
                return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
            }
            dependency->resolved_image_index = (uint32_t)target_index;
            dependency->state = XB_MACHO_RUNTIME_DEPENDENCY_RESOLVED;
            staged->edges[staged->edge_count].dependent_index =
                (uint32_t)image_index;
            staged->edges[staged->edge_count].dependency_index =
                (uint32_t)target_index;
            ++staged->edge_count;
        }
        ++image_index;
    }

    if (!xb_discovery_make_root_graph_name(staged)) {
        xb_discovery_set_diagnostic(
            diagnostic, XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED,
            0u, XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
        free(staged);
        return XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED;
    }

    memset(graph_images, 0, sizeof(graph_images));
    for (image_index = 0u; image_index < staged->image_count; ++image_index) {
        memcpy(graph_images[image_index].install_name,
               staged->images[image_index].install_name,
               sizeof(graph_images[image_index].install_name));
    }

    {
        xb_dyld_graph_status graph_status = xb_dyld_plan_initialization_order(
            graph_images, staged->image_count,
            staged->edges, staged->edge_count,
            staged->dependency_order,
            XB_MACHO_RUNTIME_DISCOVERY_MAX_IMAGES,
            &staged->order_count);
        if (graph_status != XB_DYLD_GRAPH_OK) {
            xb_discovery_set_diagnostic(
                diagnostic, XB_MACHO_RUNTIME_DISCOVERY_GRAPH_FAILED,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
                XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
            if (diagnostic != NULL) diagnostic->graph_status = graph_status;
            free(staged);
            return XB_MACHO_RUNTIME_DISCOVERY_GRAPH_FAILED;
        }
    }

    *out_result = *staged;
    free(staged);
    xb_discovery_set_diagnostic(
        diagnostic, XB_MACHO_RUNTIME_DISCOVERY_OK,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE,
        XB_MACHO_RUNTIME_DISCOVERY_NO_IMAGE);
    return XB_MACHO_RUNTIME_DISCOVERY_OK;
}

const char *xb_macho_runtime_discovery_status_name(
    xb_macho_runtime_discovery_status status) {
    switch (status) {
    case XB_MACHO_RUNTIME_DISCOVERY_OK: return "ok";
    case XB_MACHO_RUNTIME_DISCOVERY_INVALID_ARGUMENT:
        return "invalid_argument";
    case XB_MACHO_RUNTIME_DISCOVERY_CAPACITY_EXCEEDED:
        return "capacity_exceeded";
    case XB_MACHO_RUNTIME_DISCOVERY_ROOT_METADATA_FAILED:
        return "root_metadata_failed";
    case XB_MACHO_RUNTIME_DISCOVERY_IMAGE_METADATA_FAILED:
        return "image_metadata_failed";
    case XB_MACHO_RUNTIME_DISCOVERY_MISSING_IMAGE_ID:
        return "missing_image_id";
    case XB_MACHO_RUNTIME_DISCOVERY_DUPLICATE_IMAGE_ID:
        return "duplicate_image_id";
    case XB_MACHO_RUNTIME_DISCOVERY_PATH_CANDIDATES_FAILED:
        return "path_candidates_failed";
    case XB_MACHO_RUNTIME_DISCOVERY_PATH_TRAVERSAL:
        return "path_traversal";
    case XB_MACHO_RUNTIME_DISCOVERY_NAMESPACE_FAILED:
        return "namespace_failed";
    case XB_MACHO_RUNTIME_DISCOVERY_FILE_PROBE_FAILED:
        return "file_probe_failed";
    case XB_MACHO_RUNTIME_DISCOVERY_DEPENDENCY_NOT_FOUND:
        return "dependency_not_found";
    case XB_MACHO_RUNTIME_DISCOVERY_GRAPH_FAILED:
        return "graph_failed";
    default: return "unknown";
    }
}
