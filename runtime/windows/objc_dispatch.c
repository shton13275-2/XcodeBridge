#include "objc_dispatch.h"

#include "objc_selector_pool.h"

#include <string.h>

static int xb9_objc_registry_contains_class(
    const xb9_objc_registry *registry,
    const xb9_objc_class *class_object) {
    size_t index;
    if (registry == NULL || class_object == NULL) return 0;
    for (index = 0u; index < registry->class_count; ++index) {
        if (registry->classes[index] == class_object) return 1;
    }
    return 0;
}

static int xb9_objc_selector_name_valid(
    const char *name, size_t capacity) {
    return name != NULL && memchr(name, '\0', capacity) != NULL &&
           name[0] != '\0';
}

static const xb9_objc_class *xb9_objc_class_for_guest_pointer(
    const xb9_objc_registry *registry,
    uint64_t guest_class_pointer) {
    size_t index;
    if (registry == NULL || guest_class_pointer == 0u) return NULL;
    for (index = 0u; index < registry->class_count; ++index) {
        const xb9_objc_class *class_object = registry->classes[index];
        if (class_object != NULL &&
            (class_object->guest_class_address == guest_class_pointer ||
             (uint64_t)class_object->mapped_class_address ==
                 guest_class_pointer))
            return class_object;
    }
    return NULL;
}

typedef struct xb9_objc_guest_super_record {
    uint64_t receiver;
    uint64_t current_class;
} xb9_objc_guest_super_record;

/* Translate the public two-pointer guest objc_super record only through the
 * caller-supplied checked reader. Never cast a guest address to a host pointer. */
static xb9_objc_dispatch_status xb9_objc_guest_super2_translate(
    const xb9_objc_registry *registry,
    uintptr_t guest_descriptor_address,
    xb9_objc_super *out_super) {
    xb9_objc_guest_super_record guest_record;
    const xb9_objc_class *current_class;

    if (registry == NULL || out_super == NULL ||
        registry->read_guest_memory == NULL)
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    if (sizeof(uintptr_t) != sizeof(uint64_t) ||
        guest_descriptor_address == 0u ||
        (guest_descriptor_address & (sizeof(uint64_t) - 1u)) != 0u ||
        (uint64_t)guest_descriptor_address >
            UINT64_MAX - (uint64_t)sizeof(guest_record))
        return XB9_OBJC_DISPATCH_SUPER_DESCRIPTOR_UNREADABLE;

    memset(&guest_record, 0, sizeof(guest_record));
    if (!registry->read_guest_memory(
            registry->guest_memory_context,
            (uint64_t)guest_descriptor_address,
            &guest_record, sizeof(guest_record)))
        return XB9_OBJC_DISPATCH_SUPER_DESCRIPTOR_UNREADABLE;

    if (guest_record.receiver == 0u)
        return XB9_OBJC_DISPATCH_NIL_RECEIVER;
    current_class = xb9_objc_class_for_guest_pointer(
        registry, guest_record.current_class);
    if (current_class == NULL)
        return XB9_OBJC_DISPATCH_UNKNOWN_CLASS;

    out_super->receiver = (uintptr_t)guest_record.receiver;
    out_super->current_class = current_class;
    return XB9_OBJC_DISPATCH_OK;
}

static xb9_objc_dispatch_status xb9_objc_normalize_selector(
    const xb9_objc_registry *registry,
    xb9_objc_selector incoming_selector,
    xb9_objc_selector *out_lookup_selector,
    uintptr_t *out_imp_selector) {
    xb9_objc_selector_id identifier = 0u;
    size_t low = 0u, high;

    if (registry == NULL || incoming_selector == 0u ||
        out_lookup_selector == NULL || out_imp_selector == NULL)
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;

    if (registry->selector_alias_count == 0u) {
        *out_lookup_selector = incoming_selector;
        *out_imp_selector = incoming_selector;
        return XB9_OBJC_DISPATCH_OK;
    }

    /* Registry construction sorts aliases once. Keep the hot dispatch path
     * logarithmic even when an image set contributes many distinct SELs. */
    high = registry->selector_alias_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2u;
        uintptr_t candidate =
            registry->selector_aliases[middle].mapped_selector_address;
        if (candidate < (uintptr_t)incoming_selector) {
            low = middle + 1u;
        } else if (candidate > (uintptr_t)incoming_selector) {
            high = middle;
        } else {
            identifier = registry->selector_aliases[middle].identifier;
            break;
        }
    }
    if (identifier == 0u) return XB9_OBJC_DISPATCH_METHOD_NOT_FOUND;
    if (identifier > (xb9_objc_selector_id)registry->selector_entry_count)
        return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

    if (registry->selector_entries[identifier - 1u].identifier != identifier ||
        registry->selector_entries[identifier - 1u].canonical_host_address == 0u)
        return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

    *out_lookup_selector = (xb9_objc_selector)identifier;
    *out_imp_selector = registry->selector_entries[identifier - 1u]
                            .canonical_host_address;
    return XB9_OBJC_DISPATCH_OK;
}

xb9_objc_dispatch_status xb9_objc_registry_validate(
    const xb9_objc_registry *registry) {
    size_t class_index, object_index, alias_index;

    if (registry == NULL ||
        (registry->class_count != 0u && registry->classes == NULL) ||
        (registry->read_guest_memory == NULL &&
         registry->guest_memory_context != NULL) ||
        (registry->object_count != 0u && registry->objects == NULL) ||
        registry->class_count > 4096u ||
        registry->object_count > 16384u ||
        registry->selector_entry_count > XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES ||
        registry->selector_alias_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES)
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;

    if (registry->selector_alias_count == 0u) {
        if (registry->selector_aliases != NULL ||
            registry->selector_entry_count != 0u ||
            registry->selector_entries != NULL)
            return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
    } else {
        if (registry->selector_aliases == NULL ||
            registry->selector_entries == NULL ||
            registry->selector_entry_count == 0u)
            return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

        for (alias_index = 0u;
             alias_index < registry->selector_entry_count;
             ++alias_index) {
            const xb9_objc_selector_entry *entry =
                &registry->selector_entries[alias_index];
            if (entry->identifier !=
                    (xb9_objc_selector_id)(alias_index + 1u) ||
                entry->canonical_host_address == 0u ||
                !xb9_objc_selector_name_valid(
                    entry->name, XB9_OBJC_METADATA_NAME_CAPACITY))
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
        }

        for (alias_index = 0u;
             alias_index < registry->selector_alias_count;
             ++alias_index) {
            const xb9_objc_selector_alias *alias =
                &registry->selector_aliases[alias_index];
            if (alias->mapped_selector_address == 0u ||
                alias->identifier == 0u ||
                alias->identifier >
                    (xb9_objc_selector_id)registry->selector_entry_count ||
                (alias_index != 0u &&
                 registry->selector_aliases[alias_index - 1u]
                     .mapped_selector_address >=
                 alias->mapped_selector_address)
                )
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
        }
    }

    for (class_index = 0u; class_index < registry->class_count; ++class_index) {
        const xb9_objc_class *class_object = registry->classes[class_index];
        size_t method_index, other_index, depth;
        const xb9_objc_class *cursor;

        if (class_object == NULL || class_object->name == NULL ||
            (class_object->method_count != 0u && class_object->methods == NULL))
            return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

        if (registry->read_guest_memory != NULL) {
            if (class_object->guest_class_address == 0u ||
                class_object->mapped_class_address == 0u)
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
            for (other_index = 0u; other_index < class_index; ++other_index) {
                const xb9_objc_class *prior = registry->classes[other_index];
                if (prior->guest_class_address ==
                        class_object->guest_class_address ||
                    prior->mapped_class_address ==
                        class_object->mapped_class_address ||
                    prior->guest_class_address ==
                        (uint64_t)class_object->mapped_class_address ||
                    (uint64_t)prior->mapped_class_address ==
                        class_object->guest_class_address)
                    return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
            }
        }
        for (other_index = 0u; other_index < class_index; ++other_index) {
            if (registry->classes[other_index] == class_object)
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
        }

        if (class_object->superclass != NULL &&
            !xb9_objc_registry_contains_class(registry,
                                              class_object->superclass))
            return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

        for (method_index = 0u; method_index < class_object->method_count;
             ++method_index) {
            const xb9_objc_method *method =
                &class_object->methods[method_index];
            size_t duplicate_index;
            if (method->selector == 0u || method->implementation == NULL ||
                (registry->selector_alias_count != 0u &&
                 method->selector >
                    (xb9_objc_selector)registry->selector_entry_count))
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
            for (duplicate_index = 0u; duplicate_index < method_index;
                 ++duplicate_index) {
                if (class_object->methods[duplicate_index].selector ==
                    method->selector)
                    return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
            }
        }

        /* Bound every superclass walk by the registered class count so a
         * malformed cycle is rejected before dispatch can loop forever. */
        cursor = class_object;
        for (depth = 0u; cursor != NULL; ++depth) {
            if (depth >= registry->class_count)
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
            cursor = cursor->superclass;
        }
    }

    for (object_index = 0u; object_index < registry->object_count;
         ++object_index) {
        const xb9_objc_object_class *object = &registry->objects[object_index];
        size_t other_index;
        if (object->guest_object == 0u ||
            !xb9_objc_registry_contains_class(registry, object->class_object))
            return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
        for (other_index = 0u; other_index < object_index; ++other_index) {
            if (registry->objects[other_index].guest_object ==
                object->guest_object)
                return XB9_OBJC_DISPATCH_INVALID_REGISTRY;
        }
    }

    return XB9_OBJC_DISPATCH_OK;
}

static const xb9_objc_class *xb9_objc_class_for_receiver(
    const xb9_objc_registry *registry,
    uintptr_t receiver) {
    size_t index;
    for (index = 0u; index < registry->object_count; ++index) {
        if (registry->objects[index].guest_object == receiver)
            return registry->objects[index].class_object;
    }
    return NULL;
}

static xb9_objc_imp xb9_objc_find_implementation(
    const xb9_objc_registry *registry,
    const xb9_objc_class *start_class,
    xb9_objc_selector selector) {
    const xb9_objc_class *class_object = start_class;
    size_t depth = 0u;

    while (class_object != NULL && depth < registry->class_count) {
        size_t method_index;
        for (method_index = 0u; method_index < class_object->method_count;
             ++method_index) {
            if (class_object->methods[method_index].selector == selector)
                return class_object->methods[method_index].implementation;
        }
        class_object = class_object->superclass;
        ++depth;
    }
    return NULL;
}

xb9_objc_dispatch_status xb9_objc_runtime_resolve(
    const xb9_objc_registry *registry,
    uintptr_t receiver,
    xb9_objc_selector selector,
    xb9_objc_imp *out_implementation) {
    const xb9_objc_class *class_object;
    xb9_objc_dispatch_status status;
    xb9_objc_selector lookup_selector = 0u;
    uintptr_t ignored_imp_selector = 0u;

    if (out_implementation == NULL || selector == 0u)
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    *out_implementation = NULL;

    status = xb9_objc_registry_validate(registry);
    if (status != XB9_OBJC_DISPATCH_OK) return status;
    if (receiver == 0u) return XB9_OBJC_DISPATCH_NIL_RECEIVER;

    class_object = xb9_objc_class_for_receiver(registry, receiver);
    if (class_object == NULL) return XB9_OBJC_DISPATCH_UNKNOWN_RECEIVER;

    status = xb9_objc_normalize_selector(
        registry, selector, &lookup_selector, &ignored_imp_selector);
    if (status != XB9_OBJC_DISPATCH_OK) return status;

    *out_implementation =
        xb9_objc_find_implementation(registry, class_object, lookup_selector);
    return *out_implementation != NULL
        ? XB9_OBJC_DISPATCH_OK : XB9_OBJC_DISPATCH_METHOD_NOT_FOUND;
}

xb9_objc_dispatch_status xb9_objc_runtime_resolve_super2(
    const xb9_objc_registry *registry,
    const xb9_objc_super *super_record,
    xb9_objc_selector selector,
    xb9_objc_imp *out_implementation) {
    xb9_objc_dispatch_status status;
    const xb9_objc_class *lookup_start;
    xb9_objc_selector lookup_selector = 0u;
    uintptr_t ignored_imp_selector = 0u;

    if (out_implementation == NULL || super_record == NULL || selector == 0u)
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    *out_implementation = NULL;

    status = xb9_objc_registry_validate(registry);
    if (status != XB9_OBJC_DISPATCH_OK) return status;
    if (super_record->receiver == 0u)
        return XB9_OBJC_DISPATCH_NIL_RECEIVER;
    if (!xb9_objc_registry_contains_class(registry,
                                          super_record->current_class))
        return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

    status = xb9_objc_normalize_selector(
        registry, selector, &lookup_selector, &ignored_imp_selector);
    if (status != XB9_OBJC_DISPATCH_OK) return status;

    /* objc_msgSendSuper2 starts lookup at current_class->superclass. */
    lookup_start = super_record->current_class->superclass;
    *out_implementation =
        xb9_objc_find_implementation(registry, lookup_start, lookup_selector);
    return *out_implementation != NULL
        ? XB9_OBJC_DISPATCH_OK : XB9_OBJC_DISPATCH_METHOD_NOT_FOUND;
}

xb9_objc_dispatch_status xb9_objc_dispatch_binding_validate(
    const xb9_objc_dispatch_binding *binding) {
    if (binding == NULL || binding->registry == NULL ||
        (binding->kind != XB9_OBJC_DISPATCH_ORDINARY &&
         binding->kind != XB9_OBJC_DISPATCH_SUPER2))
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    return xb9_objc_registry_validate(binding->registry);
}

xb9_objc_imp XB9_OBJC_WIN64_ABI xb9_objc_dispatch_resolve_win64(
    const xb9_objc_dispatch_binding *binding,
    uintptr_t receiver_or_super,
    xb9_objc_selector selector,
    uint32_t *out_status,
    uintptr_t *out_guest_receiver,
    uintptr_t *out_canonical_selector) {
    xb9_objc_imp implementation = NULL;
    xb9_objc_dispatch_status status;
    uintptr_t guest_receiver = receiver_or_super;
    xb9_objc_selector lookup_selector = 0u;
    uintptr_t canonical_selector = 0u;

    if (out_status == NULL || out_guest_receiver == NULL ||
        out_canonical_selector == NULL)
        return NULL;
    *out_status = (uint32_t)XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    *out_guest_receiver = 0u;
    *out_canonical_selector = 0u;
    if (xb9_objc_dispatch_binding_validate(binding) !=
        XB9_OBJC_DISPATCH_OK)
        return NULL;

    if (binding->kind == XB9_OBJC_DISPATCH_SUPER2) {
        if (binding->registry->read_guest_memory != NULL) {
            xb9_objc_super translated_super;
            status = xb9_objc_guest_super2_translate(
                binding->registry, receiver_or_super, &translated_super);
            if (status == XB9_OBJC_DISPATCH_OK) {
                guest_receiver = translated_super.receiver;
                status = xb9_objc_runtime_resolve_super2(
                    binding->registry, &translated_super, selector,
                    &implementation);
            }
        } else {
            size_t class_index;
            int has_mapped_class_addresses = 0;
            for (class_index = 0u;
                 class_index < binding->registry->class_count;
                 ++class_index) {
                const xb9_objc_class *class_object =
                    binding->registry->classes[class_index];
                if (class_object->guest_class_address != 0u ||
                    class_object->mapped_class_address != 0u) {
                    has_mapped_class_addresses = 1;
                    break;
                }
            }

            /* The host-pointer compatibility path is limited to the original
             * synthetic XB9-117 registry, whose classes have neither guest VM
             * nor mapped host addresses. A metadata-backed registry without a
             * reader fails closed instead of reinterpreting a guest address. */
            if (has_mapped_class_addresses ||
                binding->registry->class_count == 0u) {
                status = XB9_OBJC_DISPATCH_SUPER_DESCRIPTOR_UNREADABLE;
            } else {
                const xb9_objc_super *super_record =
                    (const xb9_objc_super *)receiver_or_super;
                if (super_record != NULL)
                    guest_receiver = super_record->receiver;
                status = xb9_objc_runtime_resolve_super2(
                    binding->registry, super_record, selector, &implementation);
            }
        }
    } else {
        status = xb9_objc_runtime_resolve(
            binding->registry, receiver_or_super, selector, &implementation);
    }

    if (status == XB9_OBJC_DISPATCH_OK) {
        status = xb9_objc_normalize_selector(
            binding->registry, selector, &lookup_selector,
            &canonical_selector);
    }

    *out_status = (uint32_t)status;
    if (status == XB9_OBJC_DISPATCH_OK) {
        *out_guest_receiver = guest_receiver;
        *out_canonical_selector = canonical_selector;
        return implementation;
    }
    return NULL;
}
