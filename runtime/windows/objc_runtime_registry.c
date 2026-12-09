#include "objc_runtime_registry.h"

#include <stdlib.h>
#include <string.h>

#define XB9_OBJC_RUNTIME_REGISTRY_COOKIE UINT64_C(0x5842394f424a4352)

static int xb9_runtime_string_valid(const char *value, size_t capacity) {
    return value != NULL && value[0] != '\0' &&
           memchr(value, '\0', capacity) != NULL;
}

static int xb9_runtime_storage_is_empty(
    const xb9_objc_runtime_registry_storage *storage) {
    return storage != NULL &&
        storage->owned_classes == NULL &&
        storage->class_refs == NULL &&
        storage->owned_methods == NULL &&
        storage->owned_objects == NULL &&
        storage->owned_selector_entries == NULL &&
        storage->owned_selector_aliases == NULL &&
        storage->owned_class_names == NULL &&
        storage->registry.classes == NULL &&
        storage->registry.class_count == 0u &&
        storage->registry.objects == NULL &&
        storage->registry.object_count == 0u &&
        storage->registry.selector_entries == NULL &&
        storage->registry.selector_entry_count == 0u &&
        storage->registry.selector_aliases == NULL &&
        storage->registry.selector_alias_count == 0u &&
        storage->registry.read_guest_memory == NULL &&
        storage->registry.guest_memory_context == NULL &&
        storage->ordinary_binding.registry == NULL &&
        storage->super2_binding.registry == NULL &&
        storage->class_count == 0u &&
        storage->method_count == 0u &&
        storage->object_count == 0u &&
        storage->selector_entry_count == 0u &&
        storage->selector_alias_count == 0u &&
        storage->owner_cookie == 0u;
}

static void xb9_runtime_storage_release_fields(
    xb9_objc_runtime_registry_storage *storage) {
    if (storage == NULL) return;
    free(storage->owned_classes);
    free(storage->class_refs);
    free(storage->owned_methods);
    free(storage->owned_objects);
    free(storage->owned_selector_entries);
    free(storage->owned_selector_aliases);
    free(storage->owned_class_names);
    memset(storage, 0, sizeof(*storage));
}

static int xb9_runtime_alias_compare(const void *left, const void *right) {
    const xb9_objc_selector_alias *a =
        (const xb9_objc_selector_alias *)left;
    const xb9_objc_selector_alias *b =
        (const xb9_objc_selector_alias *)right;
    if (a->mapped_selector_address < b->mapped_selector_address) return -1;
    if (a->mapped_selector_address > b->mapped_selector_address) return 1;
    return 0;
}

static xb9_objc_selector_id xb9_runtime_find_selector_id(
    const xb9_objc_selector_alias *aliases,
    size_t alias_count,
    uintptr_t mapped_address) {
    size_t low = 0u, high = alias_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2u;
        uintptr_t candidate = aliases[middle].mapped_selector_address;
        if (candidate < mapped_address) {
            low = middle + 1u;
        } else if (candidate > mapped_address) {
            high = middle;
        } else {
            return aliases[middle].identifier;
        }
    }
    return 0u;
}

static int xb9_runtime_class_name_unique(
    const xb9_objc_runtime_class_candidate *classes,
    size_t prior_count,
    const char *name) {
    size_t index;
    for (index = 0u; index < prior_count; ++index) {
        if (strcmp(classes[index].name, name) == 0) return 0;
    }
    return 1;
}

static int xb9_runtime_class_addresses_unique(
    const xb9_objc_runtime_class_candidate *classes,
    size_t prior_count,
    uint64_t guest_vm_address,
    uintptr_t mapped_host_address) {
    size_t index;
    if (guest_vm_address == 0u || mapped_host_address == 0u ||
        (guest_vm_address & UINT64_C(7)) != 0u ||
        (mapped_host_address & (uintptr_t)7u) != 0u)
        return 0;
    for (index = 0u; index < prior_count; ++index) {
        uint64_t prior_guest = classes[index].class_vm_address;
        uintptr_t prior_host = classes[index].class_host_address;
        if (prior_guest == guest_vm_address ||
            prior_host == mapped_host_address ||
            prior_guest == (uint64_t)mapped_host_address ||
            (uint64_t)prior_host == guest_vm_address)
            return 0;
    }
    return 1;
}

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
    xb9_objc_runtime_registry_storage *out_storage) {
    xb9_objc_runtime_registry_storage staged = {0};
    uint8_t *method_seen = NULL;
    uint8_t *selector_seen = NULL;
    size_t index, method_index;
    xb9_objc_runtime_registry_status status =
        XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT;

    if (out_storage == NULL || !xb9_runtime_storage_is_empty(out_storage))
        return XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT;
    if ((class_count != 0u && classes == NULL) ||
        (method_count != 0u && methods == NULL) ||
        (selector_entry_count != 0u && selector_entries == NULL) ||
        (selector_alias_count != 0u && selector_aliases == NULL) ||
        (object_count != 0u && objects == NULL) ||
        class_count == 0u ||
        class_count > XB9_OBJC_REGISTRATION_MAX_CLASSES ||
        method_count > XB9_OBJC_REGISTRATION_MAX_METHODS ||
        selector_entry_count > XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES ||
        selector_alias_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES ||
        object_count > XB9_OBJC_RUNTIME_REGISTRY_MAX_OBJECTS ||
        ((selector_entry_count == 0u) != (selector_alias_count == 0u)))
        return XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT;

    if (sizeof(uintptr_t) != sizeof(uint64_t) ||
        sizeof(xb9_objc_imp) != sizeof(uintptr_t))
        return XB9_OBJC_RUNTIME_REGISTRY_UNSUPPORTED_PLATFORM;

    if (class_count > SIZE_MAX / sizeof(*staged.owned_classes) ||
        class_count > SIZE_MAX / sizeof(*staged.class_refs) ||
        method_count > SIZE_MAX / sizeof(*staged.owned_methods) ||
        object_count > SIZE_MAX / sizeof(*staged.owned_objects) ||
        selector_entry_count >
            SIZE_MAX / sizeof(*staged.owned_selector_entries) ||
        selector_alias_count >
            SIZE_MAX / sizeof(*staged.owned_selector_aliases) ||
        class_count >
            SIZE_MAX / XB9_OBJC_METADATA_NAME_CAPACITY)
        return XB9_OBJC_RUNTIME_REGISTRY_CAPACITY_EXCEEDED;

    staged.owned_classes = (xb9_objc_class *)calloc(
        class_count, sizeof(*staged.owned_classes));
    staged.class_refs = (const xb9_objc_class **)calloc(
        class_count, sizeof(*staged.class_refs));
    staged.owned_class_names = (char *)calloc(
        class_count, XB9_OBJC_METADATA_NAME_CAPACITY);
    if (method_count != 0u)
        staged.owned_methods = (xb9_objc_method *)calloc(
            method_count, sizeof(*staged.owned_methods));
    if (object_count != 0u)
        staged.owned_objects = (xb9_objc_object_class *)calloc(
            object_count, sizeof(*staged.owned_objects));
    if (selector_entry_count != 0u) {
        staged.owned_selector_entries = (xb9_objc_selector_entry *)calloc(
            selector_entry_count, sizeof(*staged.owned_selector_entries));
        staged.owned_selector_aliases = (xb9_objc_selector_alias *)calloc(
            selector_alias_count, sizeof(*staged.owned_selector_aliases));
        selector_seen = (uint8_t *)calloc(selector_entry_count, sizeof(*selector_seen));
    }
    if (method_count != 0u)
        method_seen = (uint8_t *)calloc(method_count, sizeof(*method_seen));

    if (staged.owned_classes == NULL || staged.class_refs == NULL ||
        staged.owned_class_names == NULL ||
        (method_count != 0u &&
         (staged.owned_methods == NULL || method_seen == NULL)) ||
        (object_count != 0u && staged.owned_objects == NULL) ||
        (selector_entry_count != 0u &&
         (staged.owned_selector_entries == NULL ||
          staged.owned_selector_aliases == NULL || selector_seen == NULL))) {
        status = XB9_OBJC_RUNTIME_REGISTRY_ALLOCATION_FAILED;
        goto cleanup;
    }

    for (index = 0u; index < selector_entry_count; ++index) {
        const xb9_objc_selector_entry *entry = &selector_entries[index];
        if (entry->identifier != (xb9_objc_selector_id)(index + 1u) ||
            entry->canonical_host_address == 0u ||
            !xb9_runtime_string_valid(
                entry->name, XB9_OBJC_METADATA_NAME_CAPACITY)) {
            status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
            goto cleanup;
        }
    }

    if (selector_alias_count != 0u) {
        memcpy(staged.owned_selector_aliases, selector_aliases,
               selector_alias_count * sizeof(*selector_aliases));
        qsort(staged.owned_selector_aliases, selector_alias_count,
              sizeof(*staged.owned_selector_aliases),
              xb9_runtime_alias_compare);
        for (index = 0u; index < selector_alias_count; ++index) {
            const xb9_objc_selector_alias *alias =
                &staged.owned_selector_aliases[index];
            if (alias->mapped_selector_address == 0u ||
                alias->identifier == 0u ||
                alias->identifier > (xb9_objc_selector_id)selector_entry_count ||
                (index != 0u &&
                 staged.owned_selector_aliases[index - 1u]
                     .mapped_selector_address ==
                 alias->mapped_selector_address)) {
                status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
                goto cleanup;
            }
            selector_seen[alias->identifier - 1u] = 1u;
        }
        for (index = 0u; index < selector_entry_count; ++index) {
            if (selector_seen[index] == 0u) {
                status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
                goto cleanup;
            }
        }
        memcpy(staged.owned_selector_entries, selector_entries,
               selector_entry_count * sizeof(*selector_entries));
    }

    for (index = 0u; index < class_count; ++index) {
        const xb9_objc_runtime_class_candidate *candidate = &classes[index];
        xb9_objc_class *runtime_class = &staged.owned_classes[index];
        size_t name_length;

        if (!xb9_runtime_string_valid(
                candidate->name, XB9_OBJC_METADATA_NAME_CAPACITY) ||
            candidate->class_host_address == 0u ||
            (candidate->class_vm_address & (uint64_t)7u) != 0u ||
            !xb9_runtime_class_name_unique(
                classes, index, candidate->name) ||
            !xb9_runtime_class_addresses_unique(
                classes, index, candidate->class_vm_address,
                candidate->class_host_address) ||
            candidate->first_method > method_count ||
            candidate->method_count > method_count - candidate->first_method) {
            status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
            goto cleanup;
        }

        if (candidate->superclass_resolution == XB9_OBJC_SUPERCLASS_ROOT) {
            if (candidate->superclass_class_index != SIZE_MAX ||
                candidate->superclass_host_address != 0u) {
                status = XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID;
                goto cleanup;
            }
        } else if (candidate->superclass_resolution ==
                       XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL ||
                   candidate->superclass_resolution ==
                       XB9_OBJC_SUPERCLASS_RESOLVED_IMPORTED) {
            size_t parent = candidate->superclass_class_index;
            if (parent >= class_count || parent == index ||
                candidate->superclass_host_address == 0u ||
                candidate->superclass_host_address !=
                    classes[parent].class_host_address) {
                status = XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID;
                goto cleanup;
            }
        } else {
            status = XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID;
            goto cleanup;
        }

        name_length = strlen(candidate->name);
        memcpy(staged.owned_class_names +
                   index * XB9_OBJC_METADATA_NAME_CAPACITY,
               candidate->name, name_length + 1u);
        runtime_class->name = staged.owned_class_names +
            index * XB9_OBJC_METADATA_NAME_CAPACITY;
        runtime_class->guest_class_address = candidate->class_vm_address;
        runtime_class->mapped_class_address = candidate->class_host_address;
        runtime_class->method_count = candidate->method_count;
        runtime_class->methods = candidate->method_count == 0u
            ? NULL : &staged.owned_methods[candidate->first_method];
        runtime_class->superclass =
            candidate->superclass_class_index == SIZE_MAX
            ? NULL
            : &staged.owned_classes[candidate->superclass_class_index];
        staged.class_refs[index] = runtime_class;

        for (method_index = candidate->first_method;
             method_index < candidate->first_method + candidate->method_count;
             ++method_index) {
            const xb9_objc_runtime_method_candidate *method =
                &methods[method_index];
            xb9_objc_method *runtime_method =
                &staged.owned_methods[method_index];
            xb9_objc_selector_id identifier;
            xb9_objc_imp implementation = NULL;

            if (method_seen[method_index] != 0u ||
                method->image_index != candidate->image_index ||
                method->class_index != candidate->class_index ||
                method->selector_host_address == 0u ||
                method->implementation_host_address == 0u ||
                method->entry_host_address == 0u ||
                method->relative_entry > 1u ||
                !xb9_runtime_string_valid(
                    method->selector, XB9_OBJC_METADATA_NAME_CAPACITY) ||
                !xb9_runtime_string_valid(
                    method->type_encoding, XB9_OBJC_METADATA_NAME_CAPACITY)) {
                status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
                goto cleanup;
            }

            identifier = xb9_runtime_find_selector_id(
                staged.owned_selector_aliases, selector_alias_count,
                method->selector_host_address);
            if (identifier == 0u) {
                status = XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_UNRESOLVED;
                goto cleanup;
            }
            if (strcmp(staged.owned_selector_entries[identifier - 1u].name,
                       method->selector) != 0) {
                status = XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_MISMATCH;
                goto cleanup;
            }

            memcpy(&implementation, &method->implementation_host_address,
                   sizeof(implementation));
            if (implementation == NULL) {
                status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
                goto cleanup;
            }
            runtime_method->selector = (xb9_objc_selector)identifier;
            runtime_method->implementation = implementation;
            method_seen[method_index] = 1u;
        }
    }

    for (index = 0u; index < method_count; ++index) {
        if (method_seen[index] == 0u) {
            status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
            goto cleanup;
        }
    }

    /* The registration plan already checked the graph; repeat a bounded
     * traversal here so malformed caller-supplied candidates cannot cycle. */
    for (index = 0u; index < class_count; ++index) {
        const xb9_objc_class *cursor = &staged.owned_classes[index];
        size_t depth;
        for (depth = 0u; cursor != NULL; ++depth) {
            size_t parent_index;
            if (depth >= class_count) {
                status = XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID;
                goto cleanup;
            }
            for (parent_index = 0u; parent_index < class_count; ++parent_index) {
                if (&staged.owned_classes[parent_index] == cursor)
                    break;
            }
            if (parent_index == class_count) {
                status = XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID;
                goto cleanup;
            }
            cursor = cursor->superclass;
        }
    }

    if (object_count != 0u) {
        for (index = 0u; index < object_count; ++index) {
            size_t prior;
            if (objects[index].guest_object == 0u ||
                objects[index].class_index >= class_count) {
                status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
                goto cleanup;
            }
            for (prior = 0u; prior < index; ++prior) {
                if (objects[prior].guest_object == objects[index].guest_object) {
                    status = XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES;
                    goto cleanup;
                }
            }
            staged.owned_objects[index].guest_object =
                objects[index].guest_object;
            staged.owned_objects[index].class_object =
                &staged.owned_classes[objects[index].class_index];
        }
    }

    staged.registry.classes = staged.class_refs;
    staged.registry.class_count = class_count;
    staged.registry.objects = staged.owned_objects;
    staged.registry.object_count = object_count;
    staged.registry.selector_entries = staged.owned_selector_entries;
    staged.registry.selector_entry_count = selector_entry_count;
    staged.registry.selector_aliases = staged.owned_selector_aliases;
    staged.registry.selector_alias_count = selector_alias_count;
    staged.registry.read_guest_memory = read_guest_memory;
    staged.registry.guest_memory_context = guest_memory_context;
    staged.ordinary_binding.registry = &staged.registry;
    staged.ordinary_binding.kind = XB9_OBJC_DISPATCH_ORDINARY;
    staged.super2_binding.registry = &staged.registry;
    staged.super2_binding.kind = XB9_OBJC_DISPATCH_SUPER2;
    staged.class_count = class_count;
    staged.method_count = method_count;
    staged.object_count = object_count;
    staged.selector_entry_count = selector_entry_count;
    staged.selector_alias_count = selector_alias_count;
    staged.owner_cookie = XB9_OBJC_RUNTIME_REGISTRY_COOKIE;

    if (xb9_objc_dispatch_binding_validate(&staged.ordinary_binding) !=
            XB9_OBJC_DISPATCH_OK ||
        xb9_objc_dispatch_binding_validate(&staged.super2_binding) !=
            XB9_OBJC_DISPATCH_OK) {
        status = XB9_OBJC_RUNTIME_REGISTRY_DISPATCH_REJECTED;
        goto cleanup;
    }

    *out_storage = staged;
    out_storage->registry = staged.registry;
    out_storage->ordinary_binding.registry = &out_storage->registry;
    out_storage->super2_binding.registry = &out_storage->registry;
    memset(&staged, 0, sizeof(staged));
    status = XB9_OBJC_RUNTIME_REGISTRY_OK;

cleanup:
    free(method_seen);
    free(selector_seen);
    xb9_runtime_storage_release_fields(&staged);
    return status;
}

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
    xb9_objc_runtime_registry_storage *out_storage) {
    return xb9_objc_runtime_registry_build_with_guest_memory_reader(
        classes, class_count, methods, method_count,
        selector_entries, selector_entry_count,
        selector_aliases, selector_alias_count,
        objects, object_count, NULL, NULL, out_storage);
}

xb9_objc_runtime_registry_status xb9_objc_runtime_registry_destroy(
    xb9_objc_runtime_registry_storage *storage) {
    if (storage == NULL) return XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT;
    if (xb9_runtime_storage_is_empty(storage))
        return XB9_OBJC_RUNTIME_REGISTRY_OK;
    if (storage->owner_cookie != XB9_OBJC_RUNTIME_REGISTRY_COOKIE)
        return XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT;
    xb9_runtime_storage_release_fields(storage);
    return XB9_OBJC_RUNTIME_REGISTRY_OK;
}

const char *xb9_objc_runtime_registry_status_name(
    xb9_objc_runtime_registry_status status) {
    switch (status) {
    case XB9_OBJC_RUNTIME_REGISTRY_OK: return "ok";
    case XB9_OBJC_RUNTIME_REGISTRY_INVALID_ARGUMENT:
        return "invalid_argument";
    case XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES:
        return "malformed_candidates";
    case XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_UNRESOLVED:
        return "selector_unresolved";
    case XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_MISMATCH:
        return "selector_mismatch";
    case XB9_OBJC_RUNTIME_REGISTRY_SUPERCLASS_INVALID:
        return "superclass_invalid";
    case XB9_OBJC_RUNTIME_REGISTRY_CAPACITY_EXCEEDED:
        return "capacity_exceeded";
    case XB9_OBJC_RUNTIME_REGISTRY_ALLOCATION_FAILED:
        return "allocation_failed";
    case XB9_OBJC_RUNTIME_REGISTRY_DISPATCH_REJECTED:
        return "dispatch_rejected";
    case XB9_OBJC_RUNTIME_REGISTRY_UNSUPPORTED_PLATFORM:
        return "unsupported_platform";
    default: return "unknown";
    }
}
