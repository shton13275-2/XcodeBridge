#ifndef XB9_OBJC_RUNTIME_REGISTRATION_PLAN_H
#define XB9_OBJC_RUNTIME_REGISTRATION_PLAN_H

#include "macho_runtime_application.h"
#include "macho_runtime_dependency_discovery.h"
#include "objc_class_graph.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_OBJC_REGISTRATION_MAX_CLASSES XB9_OBJC_CLASS_GRAPH_MAX_CLASSES
#define XB9_OBJC_REGISTRATION_MAX_METHODS 16384u
#define XB9_OBJC_RUNTIME_CLASS_LAYOUT_SIZE 40u
#define XB9_OBJC_RUNTIME_SUPERCLASS_FIELD_OFFSET 8u

typedef enum xb9_objc_registration_status {
    XB9_OBJC_REGISTRATION_OK = 0,
    XB9_OBJC_REGISTRATION_INVALID_ARGUMENT,
    XB9_OBJC_REGISTRATION_APPLICATION_NOT_READY,
    XB9_OBJC_REGISTRATION_MALFORMED_DISCOVERY,
    XB9_OBJC_REGISTRATION_METADATA_MISMATCH,
    XB9_OBJC_REGISTRATION_DUPLICATE_CLASS,
    XB9_OBJC_REGISTRATION_CAPACITY_EXCEEDED,
    XB9_OBJC_REGISTRATION_ALLOCATION_FAILED,
    XB9_OBJC_REGISTRATION_CLASS_UNMAPPED,
    XB9_OBJC_REGISTRATION_METHOD_ENTRY_UNMAPPED,
    XB9_OBJC_REGISTRATION_IMPLEMENTATION_NOT_EXECUTABLE,
    XB9_OBJC_REGISTRATION_SUPERCLASS_UNRESOLVED,
    XB9_OBJC_REGISTRATION_SUPERCLASS_AMBIGUOUS,
    XB9_OBJC_REGISTRATION_SUPERCLASS_POINTER_MISMATCH,
    XB9_OBJC_REGISTRATION_GRAPH_FAILED
} xb9_objc_registration_status;

/*
 * Immutable candidate for a class already present in a mapped Mach-O image.
 * superclass_class_index is a flattened index into the returned class array,
 * or SIZE_MAX for root classes. This is descriptive metadata only: no class
 * registration, isa mutation, method-list rewrite, or IMP invocation occurs.
 */
typedef struct xb9_objc_runtime_class_candidate {
    size_t image_index;
    size_t class_index;
    size_t superclass_class_index;
    size_t first_method;
    size_t method_count;
    uint64_t class_vm_address;
    uintptr_t class_host_address;
    uintptr_t superclass_host_address;
    xb9_objc_superclass_resolution superclass_resolution;
    char name[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_runtime_class_candidate;

/*
 * A method entry and implementation address validated against the mapped
 * segment protections of the owning image. Selector and type strings are
 * copied into the staged result so the plan does not borrow parser buffers.
 */
typedef struct xb9_objc_runtime_method_candidate {
    size_t image_index;
    size_t class_index;
    uint64_t entry_vm_address;
    uint64_t selector_vm_address;
    uint64_t implementation_vm_address;
    uintptr_t selector_host_address;
    uintptr_t entry_host_address;
    uintptr_t implementation_host_address;
    uint8_t relative_entry;
    char selector[XB9_OBJC_METADATA_NAME_CAPACITY];
    char type_encoding[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_runtime_method_candidate;

typedef struct xb9_objc_registration_diagnostic {
    xb9_objc_registration_status status;
    size_t image_index;
    size_t class_index;
    size_t method_index;
    xb9_objc_class_graph_status graph_status;
} xb9_objc_registration_diagnostic;

/*
 * Build a registration candidate plan from the completed application mapping
 * and one already-inspected metadata view per discovered image (root first).
 *
 * The metadata views must be produced from the exact immutable file slices
 * retained by application_result using the XB9-118/119 metadata readers.
 * Image identity and ordered dependency names are checked against discovery
 * and mapping results. Class objects, method-list entries, and IMPs are
 * translated only when their full ranges are covered by mapped segments with
 * the required read/execute protection.
 *
 * Every resolved class_t.superclass field in mapped memory must already equal
 * the mapped host address of the graph-resolved parent. Root superclass fields
 * must be null. Unresolved/ambiguous parents are rejected; no pointer is
 * guessed or patched. Output arrays are copied only after complete validation.
 *
 * This produces candidates only. It does not register classes with a live
 * Objective-C runtime, rewrite class metadata, or invoke method IMPs.
 */
xb9_objc_registration_status xb9_objc_runtime_registration_plan_build(
    const xb_macho_runtime_discovery_result *discovery,
    const xb_macho_runtime_application_result *application,
    const xb9_objc_metadata_image_view *metadata_images,
    size_t metadata_image_count,
    xb9_objc_runtime_class_candidate *out_classes,
    size_t class_capacity,
    size_t *out_class_count,
    xb9_objc_runtime_method_candidate *out_methods,
    size_t method_capacity,
    size_t *out_method_count,
    xb9_objc_registration_diagnostic *diagnostic);

const char *xb9_objc_registration_status_name(
    xb9_objc_registration_status status);

#ifdef __cplusplus
}
#endif

#endif
