#include "objc_runtime_registry.h"
#include "objc_guest_memory.h"

#include <stdio.h>
#include <string.h>

typedef uintptr_t (XB9_OBJC_SYSV_ABI *xb9_test_entry)(
    uintptr_t receiver, uintptr_t selector, uintptr_t value);
typedef uintptr_t (XB9_OBJC_SYSV_ABI *xb9_test_imp)(
    uintptr_t receiver, uintptr_t selector, uintptr_t value);

static char g_base_selector[] = "copy";
static char g_derived_selector[] = "copy";
static char g_selref_selector[] = "copy";
static char g_unknown_selector[] = "unknown";

typedef struct xb9_test_guest_super_descriptor {
    uint64_t receiver;
    uint64_t current_class;
} xb9_test_guest_super_descriptor;

static xb9_objc_guest_memory_space g_guest_memory_space;

static uintptr_t XB9_OBJC_SYSV_ABI xb9_base_copy_imp(
    uintptr_t receiver, uintptr_t selector, uintptr_t value) {
    if (selector != (uintptr_t)g_base_selector) return 0u;
    return (uintptr_t)0xB000u + receiver + value;
}

static uintptr_t XB9_OBJC_SYSV_ABI xb9_derived_copy_imp(
    uintptr_t receiver, uintptr_t selector, uintptr_t value) {
    if (selector != (uintptr_t)g_base_selector) return 0u;
    return (uintptr_t)0xD000u + receiver + value;
}

static uintptr_t xb9_imp_address(xb9_test_imp implementation) {
    uintptr_t address = 0u;
    memcpy(&address, &implementation, sizeof(address));
    return address;
}

static void xb9_set_method(
    xb9_objc_runtime_method_candidate *method,
    size_t class_index,
    uintptr_t selector_address,
    uintptr_t implementation_address) {
    memset(method, 0, sizeof(*method));
    method->image_index = 0u;
    method->class_index = class_index;
    method->entry_vm_address = UINT64_C(0x3000) +
                               (uint64_t)class_index * UINT64_C(0x20);
    method->selector_vm_address = UINT64_C(0x4000);
    method->implementation_vm_address = UINT64_C(0x5000) +
                                        (uint64_t)class_index * UINT64_C(0x20);
    method->selector_host_address = selector_address;
    method->entry_host_address = (uintptr_t)0x6000u +
                                 (uintptr_t)class_index * 0x20u;
    method->implementation_host_address = implementation_address;
    method->relative_entry = 0u;
    memcpy(method->selector, "copy", sizeof("copy"));
    memcpy(method->type_encoding, "@@:@", sizeof("@@:@"));
}

static void xb9_initialize_classes(
    xb9_objc_runtime_class_candidate classes[2]) {
    memset(classes, 0, 2u * sizeof(*classes));

    classes[0].image_index = 0u;
    classes[0].class_index = 0u;
    classes[0].superclass_class_index = SIZE_MAX;
    classes[0].first_method = 0u;
    classes[0].method_count = 1u;
    classes[0].class_vm_address = UINT64_C(0x1000);
    classes[0].class_host_address = (uintptr_t)0xA000u;
    classes[0].superclass_host_address = 0u;
    classes[0].superclass_resolution = XB9_OBJC_SUPERCLASS_ROOT;
    memcpy(classes[0].name, "Base", sizeof("Base"));

    classes[1].image_index = 0u;
    classes[1].class_index = 1u;
    classes[1].superclass_class_index = 0u;
    classes[1].first_method = 1u;
    classes[1].method_count = 1u;
    classes[1].class_vm_address = UINT64_C(0x2000);
    classes[1].class_host_address = (uintptr_t)0xB000u;
    classes[1].superclass_host_address = (uintptr_t)0xA000u;
    classes[1].superclass_resolution = XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL;
    memcpy(classes[1].name, "Derived", sizeof("Derived"));
}

static int xb9_build_selector_candidates(
    xb9_objc_runtime_class_candidate classes[2],
    xb9_objc_runtime_method_candidate methods[2],
    xb9_objc_selector_entry entries[2],
    size_t *entry_count,
    xb9_objc_selector_alias aliases[4],
    size_t *alias_count) {
    xb9_objc_runtime_selref_candidate selref;
    _Alignas(8) uint64_t selref_slot;
    xb9_test_imp base_implementation = xb9_base_copy_imp;
    xb9_test_imp derived_implementation = xb9_derived_copy_imp;

    xb9_initialize_classes(classes);
    xb9_set_method(&methods[0], 0u, (uintptr_t)g_base_selector,
                   xb9_imp_address(base_implementation));
    xb9_set_method(&methods[1], 1u, (uintptr_t)g_derived_selector,
                   xb9_imp_address(derived_implementation));

    selref_slot = (uint64_t)(uintptr_t)g_selref_selector;
    memset(&selref, 0, sizeof(selref));
    selref.image_index = 0u;
    selref.slot_host_address = (uintptr_t)&selref_slot;
    selref.selector_host_address = (uintptr_t)g_selref_selector;
    memcpy(selref.selector, "copy", sizeof("copy"));

    memset(entries, 0, 2u * sizeof(*entries));
    memset(aliases, 0, 4u * sizeof(*aliases));
    return xb9_objc_selector_pool_build_with_selrefs(
        methods, 2u, &selref, 1u,
        entries, 2u, entry_count, aliases, 4u, alias_count) ==
        XB9_OBJC_SELECTOR_POOL_OK ? 0 : 1;
}

static int xb9_test_registry_to_dispatch(void) {
    xb9_objc_runtime_class_candidate classes[2];
    xb9_objc_runtime_method_candidate methods[2];
    xb9_objc_selector_entry entries[2];
    xb9_objc_selector_alias aliases[4];
    xb9_objc_runtime_object_binding objects[1] = {
        { (uintptr_t)0x1001u, 1u }
    };
    xb9_objc_runtime_registry_storage storage = {0};
    xb9_test_guest_super_descriptor super_descriptor;
    xb9_objc_dispatch_thunk ordinary_thunk = {0};
    xb9_objc_dispatch_thunk super_thunk = {0};
    xb9_test_entry ordinary_entry;
    xb9_test_entry super_entry;
    size_t entry_count = 0u, alias_count = 0u;
    uintptr_t actual;
    int result = 0;

    if (xb9_build_selector_candidates(
            classes, methods, entries, &entry_count, aliases, &alias_count) != 0)
        return 1;
    if (entry_count != 1u || alias_count != 3u ||
        entries[0].identifier != 1u ||
        strcmp(entries[0].name, "copy") != 0)
        return 2;

    memset(&super_descriptor, 0, sizeof(super_descriptor));
    xb9_objc_guest_memory_space_init(&g_guest_memory_space);
    if (xb9_objc_guest_memory_space_add_host_range(
            &g_guest_memory_space, &super_descriptor,
            sizeof(super_descriptor)) != XB9_OBJC_GUEST_MEMORY_OK ||
        xb9_objc_guest_memory_space_seal(&g_guest_memory_space) !=
            XB9_OBJC_GUEST_MEMORY_OK)
        return 3;

    if (xb9_objc_runtime_registry_build_with_guest_memory_reader(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u,
            xb9_objc_guest_memory_space_read, &g_guest_memory_space,
            &storage) != XB9_OBJC_RUNTIME_REGISTRY_OK)
        return 4;
    if (storage.ordinary_binding.registry != &storage.registry ||
        storage.super2_binding.registry != &storage.registry ||
        storage.registry.class_count != 2u ||
        storage.registry.selector_alias_count != 3u ||
        storage.registry.classes[1]->guest_class_address != UINT64_C(0x2000) ||
        storage.registry.classes[1]->mapped_class_address != (uintptr_t)0xB000u ||
        storage.registry.read_guest_memory !=
            xb9_objc_guest_memory_space_read ||
        storage.registry.classes[1]->superclass !=
            storage.registry.classes[0] ||
        storage.registry.classes[1]->methods[0].selector != 1u) {
        result = 11;
        goto cleanup;
    }

    if (xb9_objc_dispatch_thunk_create(
            &storage.ordinary_binding, &ordinary_thunk) !=
            XB9_OBJC_DISPATCH_THUNK_OK ||
        xb9_objc_dispatch_thunk_create(
            &storage.super2_binding, &super_thunk) !=
            XB9_OBJC_DISPATCH_THUNK_OK) {
        result = 4;
        goto cleanup;
    }

    ordinary_entry = (xb9_test_entry)ordinary_thunk.entry_point;
    super_entry = (xb9_test_entry)super_thunk.entry_point;
    super_descriptor.receiver = UINT64_C(0x1001);
    /* The mapped class pointer is distinct from its preferred VM address,
     * matching the host-address rebases written by the Mach-O loader. */
    super_descriptor.current_class = UINT64_C(0xB000);

    actual = ordinary_entry(
        (uintptr_t)0x1001u, (uintptr_t)g_selref_selector, 7u);
    if (actual != (uintptr_t)0xD000u + (uintptr_t)0x1001u + 7u) {
        result = 5;
        goto cleanup;
    }

    /* This stack descriptor is readable only because its exact memory
     * interval was explicitly registered in the sealed memory space. */
    actual = super_entry(
        (uintptr_t)&super_descriptor, (uintptr_t)g_selref_selector, 9u);
    if (actual != (uintptr_t)0xB000u + (uintptr_t)0x1001u + 9u) {
        result = 6;
        goto cleanup;
    }
    /* Also accept the preferred guest VM pointer when a caller retains it. */
    super_descriptor.current_class = UINT64_C(0x2000);
    actual = super_entry(
        (uintptr_t)&super_descriptor, (uintptr_t)g_selref_selector, 9u);
    if (actual != (uintptr_t)0xB000u + (uintptr_t)0x1001u + 9u) {
        result = 12;
        goto cleanup;
    }

    /* Unreadable descriptors, unknown guest Class addresses, and nil
     * receivers all fail closed without entering an IMP. */
    if (super_entry(
            (uintptr_t)&super_descriptor + 0x1000u,
            (uintptr_t)g_selref_selector, 9u) != 0u) {
        result = 7;
        goto cleanup;
    }
    super_descriptor.current_class = UINT64_C(0xDEAD);
    if (super_entry(
            (uintptr_t)&super_descriptor,
            (uintptr_t)g_selref_selector, 9u) != 0u) {
        result = 8;
        goto cleanup;
    }
    super_descriptor.current_class = UINT64_C(0xB000);
    super_descriptor.receiver = 0u;
    if (super_entry(
            (uintptr_t)&super_descriptor,
            (uintptr_t)g_selref_selector, 9u) != 0u) {
        result = 9;
        goto cleanup;
    }

    if (ordinary_entry(
            (uintptr_t)0x1001u, (uintptr_t)g_unknown_selector, 1u) != 0u ||
        ordinary_entry(
            (uintptr_t)0xDEADu, (uintptr_t)g_selref_selector, 1u) != 0u ||
        ordinary_entry(
            0u, (uintptr_t)g_selref_selector, 1u) != 0u) {
        result = 10;
        goto cleanup;
    }

cleanup:
    if (xb9_objc_dispatch_thunk_destroy(&super_thunk) !=
        XB9_OBJC_DISPATCH_THUNK_OK)
        result = 8;
    if (xb9_objc_dispatch_thunk_destroy(&ordinary_thunk) !=
        XB9_OBJC_DISPATCH_THUNK_OK)
        result = 9;
    if (xb9_objc_runtime_registry_destroy(&storage) !=
        XB9_OBJC_RUNTIME_REGISTRY_OK)
        result = 10;
    return result;
}

static int xb9_test_guest_class_addresses_are_unique(void) {
    xb9_objc_runtime_class_candidate classes[2];
    xb9_objc_runtime_method_candidate methods[2];
    xb9_objc_selector_entry entries[2];
    xb9_objc_selector_alias aliases[4];
    xb9_objc_runtime_object_binding objects[1] = {
        { (uintptr_t)0x1001u, 1u }
    };
    xb9_objc_runtime_registry_storage storage = {0};
    size_t entry_count = 0u, alias_count = 0u;

    if (xb9_build_selector_candidates(
            classes, methods, entries, &entry_count, aliases, &alias_count) != 0)
        return 1;
    classes[1].class_vm_address = classes[0].class_vm_address;
    if (xb9_objc_runtime_registry_build_with_guest_memory_reader(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u,
            xb9_objc_guest_memory_space_read, &g_guest_memory_space,
            &storage) != XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES ||
        storage.owner_cookie != 0u || storage.owned_classes != NULL)
        return 2;

    classes[1].class_vm_address = 0u;
    if (xb9_objc_runtime_registry_build_with_guest_memory_reader(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u,
            xb9_objc_guest_memory_space_read, &g_guest_memory_space,
            &storage) != XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES ||
        storage.owner_cookie != 0u || storage.owned_classes != NULL)
        return 3;

    classes[1].class_vm_address = UINT64_C(0x2000);
    classes[1].class_host_address = classes[0].class_host_address;
    if (xb9_objc_runtime_registry_build_with_guest_memory_reader(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u,
            xb9_objc_guest_memory_space_read, &g_guest_memory_space,
            &storage) != XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES ||
        storage.owner_cookie != 0u || storage.owned_classes != NULL)
        return 4;

    classes[1].class_host_address = (uintptr_t)0xB000u;
    classes[1].class_vm_address = (uint64_t)classes[0].class_host_address;
    if (xb9_objc_runtime_registry_build_with_guest_memory_reader(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u,
            xb9_objc_guest_memory_space_read, &g_guest_memory_space,
            &storage) != XB9_OBJC_RUNTIME_REGISTRY_MALFORMED_CANDIDATES ||
        storage.owner_cookie != 0u || storage.owned_classes != NULL)
        return 5;
    return 0;
}

static int xb9_test_failed_build_is_atomic(void) {
    xb9_objc_runtime_class_candidate classes[2];
    xb9_objc_runtime_method_candidate methods[2];
    xb9_objc_selector_entry entries[2];
    xb9_objc_selector_alias aliases[4];
    xb9_objc_runtime_object_binding objects[1] = {
        { (uintptr_t)0x1001u, 1u }
    };
    xb9_objc_runtime_registry_storage storage = {0};
    size_t entry_count = 0u, alias_count = 0u;

    if (xb9_build_selector_candidates(
            classes, methods, entries, &entry_count, aliases, &alias_count) != 0)
        return 1;
    methods[1].selector_host_address = (uintptr_t)g_unknown_selector;
    if (xb9_objc_runtime_registry_build(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u, &storage) !=
            XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_UNRESOLVED ||
        storage.owner_cookie != 0u || storage.owned_classes != NULL ||
        storage.registry.classes != NULL)
        return 2;

    methods[1].selector_host_address = (uintptr_t)g_derived_selector;
    memcpy(methods[1].selector, "other", sizeof("other"));
    if (xb9_objc_runtime_registry_build(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u, &storage) !=
            XB9_OBJC_RUNTIME_REGISTRY_SELECTOR_MISMATCH ||
        storage.owner_cookie != 0u || storage.owned_classes != NULL)
        return 3;
    return 0;
}

static int xb9_test_metadata_registry_without_reader_fails_closed(void) {
    xb9_objc_runtime_class_candidate classes[2];
    xb9_objc_runtime_method_candidate methods[2];
    xb9_objc_selector_entry entries[2];
    xb9_objc_selector_alias aliases[4];
    xb9_objc_runtime_object_binding objects[1] = {
        { (uintptr_t)0x1001u, 1u }
    };
    xb9_objc_runtime_registry_storage storage = {0};
    xb9_objc_dispatch_thunk thunk = {0};
    xb9_test_entry entry;
    size_t entry_count = 0u, alias_count = 0u;
    uintptr_t actual;
    int result = 0;

    if (xb9_build_selector_candidates(
            classes, methods, entries, &entry_count, aliases, &alias_count) != 0)
        return 1;
    if (xb9_objc_runtime_registry_build(
            classes, 2u, methods, 2u, entries, entry_count,
            aliases, alias_count, objects, 1u, &storage) !=
            XB9_OBJC_RUNTIME_REGISTRY_OK)
        return 2;
    if (xb9_objc_dispatch_thunk_create(
            &storage.super2_binding, &thunk) != XB9_OBJC_DISPATCH_THUNK_OK) {
        result = 3;
        goto cleanup;
    }

    entry = (xb9_test_entry)thunk.entry_point;
    /* 0x7000 is deliberately not a host pointer. No reader means a
     * metadata-backed registry must reject it before any dereference. */
    actual = entry((uintptr_t)0x7000u, (uintptr_t)g_selref_selector, 3u);
    if (actual != 0u) result = 4;

cleanup:
    if (xb9_objc_dispatch_thunk_destroy(&thunk) !=
        XB9_OBJC_DISPATCH_THUNK_OK)
        result = 5;
    if (xb9_objc_runtime_registry_destroy(&storage) !=
        XB9_OBJC_RUNTIME_REGISTRY_OK)
        result = 6;
    return result;
}

int main(void) {
    int result = xb9_test_registry_to_dispatch();
    if (result != 0) return 10 + result;
    result = xb9_test_failed_build_is_atomic();
    if (result != 0) return 30 + result;
    result = xb9_test_guest_class_addresses_are_unique();
    if (result != 0) return 50 + result;
    result = xb9_test_metadata_registry_without_reader_fails_closed();
    if (result != 0) return 70 + result;

    puts("XB9_124_REGISTRATION_CANDIDATES_BUILD_IMMUTABLE_DISPATCH_REGISTRY_OK");
    puts("XB9_124_SELREF_ALIASES_NORMALIZE_TO_CANONICAL_SEL_OK");
    puts("XB9_124_ORDINARY_OVERRIDE_AND_SUPER2_DISPATCH_OK");
    puts("XB9_125_GUEST_OBJC_SUPER_TRANSLATED_ONLY_THROUGH_CHECKED_READER_OK");
    puts("XB9_126_OBJC_SUPER_DESCRIPTOR_READS_REGISTERED_STACK_RANGE_OK");
    puts("XB9_125_UNREADABLE_SUPER_UNKNOWN_CLASS_AND_NIL_FAIL_CLOSED_OK");
    puts("XB9_125_GUEST_CLASS_ADDRESS_MAPPING_IS_UNIQUE_AND_REQUIRED_OK");
    puts("XB9_125_MAPPED_CLASS_REGISTRY_WITHOUT_READER_FAILS_CLOSED_OK");
    puts("XB9_124_UNKNOWN_SELECTOR_AND_RECEIVER_FAIL_CLOSED_OK");
    puts("XB9_124_REGISTRY_BUILD_FAILURE_IS_ATOMIC_OK");
    return 0;
}
