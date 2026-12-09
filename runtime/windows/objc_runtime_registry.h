#ifndef XB9_OBJC_RUNTIME_REGISTRY_H
#define XB9_OBJC_RUNTIME_REGISTRY_H

#include "objc_dispatch.h"
#include "objc_selector_pool.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_OBJC_RUNTIME_REGISTRY_MAX_OBJECTS 16384u

/* Explicit guest-object mapping retained from XB9-117. This stage does not
 * inspect guest object memory or infer an isa representation. */
typedef struct xb9_objc_runtime_object_binding {
    uintptr_t guest_object;
    size_t class_index;
} xb9_objc_runtime_object_binding;

typedef enum xb9_objc_runtime_registry_status {
    XB9_OBJC_RUNTIME_REGISTRY_OK = 0,
    XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT,
    XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES,
    XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_UNRESOLVED,
    XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_MISMATCH,
    XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID,
    XB9_OBJC_RUNTIME_REGISTRY_CAPACITY_EXCEEDED,
    XB9_OBJC_RUNTIME_REGISTRY_ALLOCATION_FAILED,
    XB9_OBJC_RUNTIME_REGISTRY_DISPATCH_REJECTED,
    XB9_OBJC_RUNTIME_REGISTRY_UNSUPPORTED_PLATFORM
} xb9_objc_runtime_registry_status;

/*
 * Owns an immutable dispatch registry assembled from XB9-121 class/method
 * candidates and the XB9-122/123 selector pool. Initialize this object to
 * all-zero before build. Its storage and embedded bindings must remain alive
 * and immutable while any dispatch thunk refers to them. The optional memory
 * reader and its context must also outlive those thunks and be safe for
 * concurrent/reentrant calls.
 *
 * Destroy every thunk created from ordinary_binding/super2_binding before
 * destroying this owner. Guest objects remain explicit XB9-117 mappings;
 * this owner never reads or mutates guest isa, class_t, method lists or selrefs.
 */
typedef struct xb9_objc_runtime_registry_storage {
    xb9_objc_class *owned_classes;
    const xb9_objc_class **class_refs;
    xb9_objc_method *owned_methods;
    xb9_objc_object_class *owned_objects;
    xb9_objc_selector_entry *owned_selector_entries;
    xb9_objc_selector_alias *owned_selector_aliases;
    char *owned_class_names;
    xb9_objc_registry registry;
    xb9_objc_dispatch_binding ordinary_binding;
    xb9_objc_dispatch_binding super2_binding;
    size_t class_count;
    size_t method_count;
    size_t object_count;
    size_t selector_entry_count;
    size_t selector_alias_count;
    uint64_t owner_cookie;
} xb9_objc_runtime_registry_storage;

/*
 * Build a stable dispatch registry from fully validated registration
 * candidates, a canonical selector pool, and an explicit guest-object map.
 * Candidate superclass indexes are flattened class-array indexes. Selector
 * aliases are copied and sorted by mapped address for bounded binary lookup.
 * Class records retain both preferred guest VM and rebased host mapping
 * addresses so objc_super.current_class can be resolved without dereferencing
 * either pointer. Output is published only after complete validation.
 */
xb9_objc_runtime_registry_status xb9_objc_runtime_registry_build(
    const xb9_objc_runtime_class_candidate *classes,
    size_t class_count,
    const xb9_objc_runtime_method_candidate *methods,
    size_t method_count,
    const xb9_objc_selector_entry *selector_entries,
    size_t selector_entry_count,
    const xb9_objc_selector_alias *selector_aliases,
    size_t selector_alias_count,
    const xb9_objc_runtime_object_binding *objects,
    size_t object_count,
    xb9_objc_runtime_registry_storage *out_storage);

/*
 * Variant that installs a checked guest-memory reader for real guest
 * objc_super descriptors. The reader's context must outlive every thunk
 * created from this registry. A non-NULL reader requires every class
 * candidate to carry a unique nonzero class_vm_address.
 */
xb9_objc_runtime_registry_status
xb9_objc_runtime_registry_build_with_guest_memory_reader(
    const xb9_objc_runtime_class_candidate *classes,
    size_t class_count,
    const xb9_objc_runtime_method_candidate *methods,
    size_t method_count,
    const xb9_objc_selector_entry *selector_entries,
    size_t selector_entry_count,
    const xb9_objc_selector_alias *selector_aliases,
    size_t selector_alias_count,
    const xb9_objc_runtime_object_binding *objects,
    size_t object_count,
    xb9_objc_guest_memory_read_fn read_guest_memory,
    void *guest_memory_context,
    xb9_objc_runtime_registry_storage *out_storage);

xb9_objc_runtime_registry_status xb9_objc_runtime_registry_destroy(
    xb9_objc_runtime_registry_storage *storage);

const char *xb9_objc_runtime_registry_status_name(
    xb9_objc_runtime_registry_status status);

#ifdef __cplusplus
}
#endif

#endif
