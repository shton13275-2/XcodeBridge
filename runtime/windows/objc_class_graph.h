#ifndef XB9_OBJC_CLASS_GRAPH_H
#define XB9_OBJC_CLASS_GRAPH_H
#include "objc_metadata_reader.h"
#ifdef __cplusplus
extern "C" {
#endif
#define XB9_OBJC_CLASS_GRAPH_MAX_IMAGES 64u
#define XB9_OBJC_CLASS_GRAPH_MAX_CLASSES 8192u
#define XB9_OBJC_CLASS_GRAPH_NAME_LIMIT 1024u
typedef struct xb9_objc_metadata_image_view {
    const char *install_name;
    const char *const *dependency_install_names;
    size_t dependency_count;
    const xb9_objc_metadata_class *classes;
    size_t class_count;
    const xb9_objc_metadata_method *methods;
    size_t method_count;
} xb9_objc_metadata_image_view;
typedef enum xb9_objc_superclass_resolution {
    XB9_OBJC_SUPERCLASS_ROOT = 0,
    XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL,
    XB9_OBJC_SUPERCLASS_RESOLVED_IMPORTED,
    XB9_OBJC_SUPERCLASS_UNRESOLVED,
    XB9_OBJC_SUPERCLASS_AMBIGUOUS
} xb9_objc_superclass_resolution;
typedef struct xb9_objc_class_graph_node {
    size_t image_index;
    size_t class_index;
    size_t superclass_image_index;
    size_t superclass_class_index;
    size_t superclass_flat_index;
    xb9_objc_superclass_resolution superclass_resolution;
} xb9_objc_class_graph_node;
typedef enum xb9_objc_class_graph_status {
    XB9_OBJC_CLASS_GRAPH_OK = 0,
    XB9_OBJC_CLASS_GRAPH_INVALID_ARGUMENT,
    XB9_OBJC_CLASS_GRAPH_MALFORMED_METADATA,
    XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED,
    XB9_OBJC_CLASS_GRAPH_CYCLE_DETECTED
} xb9_objc_class_graph_status;
/*
 * Link class metadata from a set of already-inspected Mach-O images.
 * Raw superclass VM addresses resolve only within their owning image.
 * A chained BIND superclass resolves by library ordinal through
 * dependency_install_names[ordinal - 1], then by exact install_name and
 * class name parsed from _OBJC_CLASS_$_ClassName. Ordinal zero refers to
 * the current image. Missing candidates remain UNRESOLVED; duplicates become
 * AMBIGUOUS. No basename or path guessing is performed.
 *
 * Method ranges and metadata strings are validated. Resolved superclass
 * edges are checked for cycles. Output is staged and copied only if the
 * complete graph is valid; on failure the count is zero and caller output
 * remains unchanged.
 */
xb9_objc_class_graph_status xb9_objc_class_graph_link(
    const xb9_objc_metadata_image_view *images, size_t image_count,
    xb9_objc_class_graph_node *out_nodes, size_t node_capacity,
    size_t *out_node_count);
const char *xb9_objc_class_graph_status_name(
    xb9_objc_class_graph_status status);
#ifdef __cplusplus
}
#endif
#endif
