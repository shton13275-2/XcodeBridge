#include "objc_dispatch.h"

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

xb9_objc_dispatch_status xb9_objc_registry_validate(
    const xb9_objc_registry *registry) {
    size_t class_index, object_index;

    if (registry == NULL ||
        (registry->class_count != 0u && registry->classes == NULL) ||
        (registry->object_count != 0u && registry->objects == NULL))
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;

    for (class_index = 0u; class_index < registry->class_count; ++class_index) {
        const xb9_objc_class *class_object = registry->classes[class_index];
        size_t method_index, other_index, depth;
        const xb9_objc_class *cursor;

        if (class_object == NULL || class_object->name == NULL ||
            (class_object->method_count != 0u && class_object->methods == NULL))
            return XB9_OBJC_DISPATCH_INVALID_REGISTRY;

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
            if (method->selector == 0u || method->implementation == NULL)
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

    if (out_implementation == NULL || selector == 0u)
        return XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    *out_implementation = NULL;

    status = xb9_objc_registry_validate(registry);
    if (status != XB9_OBJC_DISPATCH_OK) return status;
    if (receiver == 0u) return XB9_OBJC_DISPATCH_NIL_RECEIVER;

    class_object = xb9_objc_class_for_receiver(registry, receiver);
    if (class_object == NULL) return XB9_OBJC_DISPATCH_UNKNOWN_RECEIVER;

    *out_implementation =
        xb9_objc_find_implementation(registry, class_object, selector);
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

    /* objc_msgSendSuper2 starts lookup at current_class->superclass. */
    lookup_start = super_record->current_class->superclass;
    *out_implementation =
        xb9_objc_find_implementation(registry, lookup_start, selector);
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
    uintptr_t *out_guest_receiver) {
    xb9_objc_imp implementation = NULL;
    xb9_objc_dispatch_status status;
    uintptr_t guest_receiver = receiver_or_super;

    if (out_status == NULL || out_guest_receiver == NULL) return NULL;
    *out_status = (uint32_t)XB9_OBJC_DISPATCH_INVALID_ARGUMENT;
    *out_guest_receiver = 0u;
    if (xb9_objc_dispatch_binding_validate(binding) !=
        XB9_OBJC_DISPATCH_OK)
        return NULL;

    if (binding->kind == XB9_OBJC_DISPATCH_SUPER2) {
        const xb9_objc_super *super_record =
            (const xb9_objc_super *)receiver_or_super;
        if (super_record != NULL) guest_receiver = super_record->receiver;
        status = xb9_objc_runtime_resolve_super2(
            binding->registry, super_record, selector, &implementation);
    } else {
        status = xb9_objc_runtime_resolve(
            binding->registry, receiver_or_super, selector, &implementation);
    }

    *out_status = (uint32_t)status;
    if (status == XB9_OBJC_DISPATCH_OK) *out_guest_receiver = guest_receiver;
    return status == XB9_OBJC_DISPATCH_OK ? implementation : NULL;
}
