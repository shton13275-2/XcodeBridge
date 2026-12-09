#include "objc_selector_pool.h"

#include <stdio.h>
#include <string.h>

static void set_method(
    xb9_objc_runtime_method_candidate *method,
    uintptr_t selector_address,
    const char *selector) {
    size_t length = strlen(selector);
    memset(method, 0, sizeof(*method));
    method->selector_host_address = selector_address;
    if (length >= sizeof(method->selector))
        length = sizeof(method->selector) - 1u;
    memcpy(method->selector, selector, length);
    method->selector[length] = '\0';
}

static int test_cross_image_interning_and_alias_lookup(void) {
    char copy_a[] = "copy";
    char copy_b[] = "copy";
    char alloc[] = "alloc";
    xb9_objc_runtime_method_candidate methods[4];
    xb9_objc_selector_entry entries[4];
    xb9_objc_selector_alias aliases[4];
    size_t entry_count = 0u, alias_count = 0u;
    xb9_objc_selector_id first_id = 0u, second_id = 0u;

    set_method(&methods[0], (uintptr_t)copy_a, "copy");
    set_method(&methods[1], (uintptr_t)copy_b, "copy");
    set_method(&methods[2], (uintptr_t)alloc, "alloc");
    set_method(&methods[3], (uintptr_t)copy_a, "copy");

    if (xb9_objc_selector_pool_build(
            methods, 4u, entries, 4u, &entry_count,
            aliases, 4u, &alias_count) != XB9_OBJC_SELECTOR_POOL_OK ||
        entry_count != 2u || alias_count != 3u)
        return 1;
    if (entries[0].identifier != 1u ||
        entries[1].identifier != 2u ||
        strcmp(entries[0].name, "copy") != 0 ||
        strcmp(entries[1].name, "alloc") != 0)
        return 2;
    if (xb9_objc_selector_pool_resolve(
            aliases, alias_count, (uintptr_t)copy_a, &first_id) !=
            XB9_OBJC_SELECTOR_POOL_OK ||
        xb9_objc_selector_pool_resolve(
            aliases, alias_count, (uintptr_t)copy_b, &second_id) !=
            XB9_OBJC_SELECTOR_POOL_OK ||
        first_id != second_id || first_id != entries[0].identifier)
        return 3;
    if (xb9_objc_selector_pool_resolve(
            aliases, alias_count, (uintptr_t)alloc, &second_id) !=
            XB9_OBJC_SELECTOR_POOL_OK ||
        second_id != entries[1].identifier)
        return 4;
    if (xb9_objc_selector_pool_resolve(
            aliases, alias_count, (uintptr_t)methods, &second_id) !=
            XB9_OBJC_SELECTOR_POOL_NOT_FOUND)
        return 5;
    return 0;
}

static int test_capacity_and_malformed_input_are_atomic(void) {
    char copy_a[] = "copy";
    char copy_b[] = "copy";
    char alloc[] = "alloc";
    xb9_objc_runtime_method_candidate methods[3];
    xb9_objc_selector_entry entries[3];
    xb9_objc_selector_alias aliases[3];
    size_t entry_count = 88u, alias_count = 77u;
    xb9_objc_selector_pool_status status;

    set_method(&methods[0], (uintptr_t)copy_a, "copy");
    set_method(&methods[1], (uintptr_t)copy_b, "copy");
    set_method(&methods[2], (uintptr_t)alloc, "alloc");
    memset(entries, 0, sizeof(entries));
    memset(aliases, 0, sizeof(aliases));
    entries[0].name[0] = 'E';
    aliases[0].mapped_selector_address = 0x1234u;

    status = xb9_objc_selector_pool_build(
        methods, 3u, entries, 1u, &entry_count,
        aliases, 3u, &alias_count);
    if (status != XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED ||
        entry_count != 0u || alias_count != 0u ||
        entries[0].name[0] != 'E' ||
        aliases[0].mapped_selector_address != 0x1234u)
        return 1;

    methods[1].selector_host_address = 0u;
    entry_count = 88u;
    alias_count = 77u;
    status = xb9_objc_selector_pool_build(
        methods, 3u, entries, 3u, &entry_count,
        aliases, 3u, &alias_count);
    if (status != XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD ||
        entry_count != 0u || alias_count != 0u ||
        entries[0].name[0] != 'E' ||
        aliases[0].mapped_selector_address != 0x1234u)
        return 2;
    return 0;
}

static int test_duplicate_alias_conflict_rejected(void) {
    xb9_objc_selector_alias aliases[2];
    xb9_objc_selector_id identifier = 99u;
    aliases[0].mapped_selector_address = 0x1000u;
    aliases[0].identifier = 1u;
    aliases[1].mapped_selector_address = 0x1000u;
    aliases[1].identifier = 2u;
    if (xb9_objc_selector_pool_resolve(
            aliases, 2u, 0x1000u, &identifier) !=
        XB9_OBJC_SELECTOR_POOL_ALIAS_COLLISION ||
        identifier != 0u)
        return 1;
    return 0;
}

static int test_overlapping_outputs_rejected(void) {
    char copy[] = "copy";
    xb9_objc_runtime_method_candidate method;
    xb9_objc_selector_entry entries[2];
    size_t entry_count = 55u, alias_count = 66u;

    memset(&method, 0, sizeof(method));
    memset(entries, 0, sizeof(entries));
    entries[0].identifier = 123u;
    set_method(&method, (uintptr_t)copy, "copy");
    if (xb9_objc_selector_pool_build(
            &method, 1u,
            entries, 1u, &entry_count,
            (xb9_objc_selector_alias *)(void *)entries, 1u, &alias_count) !=
        XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT ||
        entry_count != 55u || alias_count != 66u ||
        entries[0].identifier != 123u)
        return 1;
    return 0;
}


static int test_selrefs_extend_the_method_selector_pool(void) {
    char method_copy[] = "copy";
    char selref_copy[] = "copy";
    char selref_alloc[] = "alloc";
    xb9_objc_runtime_method_candidate methods[1];
    xb9_objc_runtime_selref_candidate selrefs[2];
    xb9_objc_selector_entry entries[4];
    xb9_objc_selector_alias aliases[4];
    _Alignas(8) uint64_t copy_slot;
    _Alignas(8) uint64_t alloc_slot;
    size_t entry_count = 0u, alias_count = 0u;
    xb9_objc_selector_id copy_id = 0u, alloc_id = 0u;

    set_method(&methods[0], (uintptr_t)method_copy, "copy");
    memset(selrefs, 0, sizeof(selrefs));
    copy_slot = (uint64_t)(uintptr_t)selref_copy;
    alloc_slot = (uint64_t)(uintptr_t)selref_alloc;
    selrefs[0].slot_host_address = (uintptr_t)&copy_slot;
    selrefs[0].selector_host_address = (uintptr_t)selref_copy;
    memcpy(selrefs[0].selector, "copy", sizeof("copy"));
    selrefs[1].slot_host_address = (uintptr_t)&alloc_slot;
    selrefs[1].selector_host_address = (uintptr_t)selref_alloc;
    memcpy(selrefs[1].selector, "alloc", sizeof("alloc"));

    if (xb9_objc_selector_pool_build_with_selrefs(
            methods, 1u, selrefs, 2u,
            entries, 4u, &entry_count, aliases, 4u, &alias_count) !=
            XB9_OBJC_SELECTOR_POOL_OK ||
        entry_count != 2u || alias_count != 3u)
        return 1;
    if (strcmp(entries[0].name, "copy") != 0 ||
        strcmp(entries[1].name, "alloc") != 0 ||
        xb9_objc_selector_pool_resolve(
            aliases, alias_count, (uintptr_t)selref_copy, &copy_id) !=
            XB9_OBJC_SELECTOR_POOL_OK ||
        xb9_objc_selector_pool_resolve(
            aliases, alias_count, (uintptr_t)selref_alloc, &alloc_id) !=
            XB9_OBJC_SELECTOR_POOL_OK ||
        copy_id != entries[0].identifier ||
        alloc_id != entries[1].identifier)
        return 2;
    return 0;
}

static int test_selrefs_extension_is_atomic(void) {
    char method_copy[] = "copy";
    char selref_alloc[] = "alloc";
    xb9_objc_runtime_method_candidate methods[1];
    xb9_objc_runtime_selref_candidate selref;
    xb9_objc_selector_entry entries[2];
    xb9_objc_selector_alias aliases[2];
    _Alignas(8) uint64_t wrong_slot;
    size_t entry_count = 55u, alias_count = 66u;

    set_method(&methods[0], (uintptr_t)method_copy, "copy");
    memset(&selref, 0, sizeof(selref));
    wrong_slot = UINT64_C(0x1234);
    selref.slot_host_address = (uintptr_t)&wrong_slot;
    selref.selector_host_address = (uintptr_t)selref_alloc;
    memcpy(selref.selector, "alloc", sizeof("alloc"));
    memset(entries, 0, sizeof(entries));
    memset(aliases, 0, sizeof(aliases));
    entries[0].identifier = 123u;
    aliases[0].mapped_selector_address = 456u;
    if (xb9_objc_selector_pool_build_with_selrefs(
            methods, 1u, &selref, 1u,
            entries, 2u, &entry_count, aliases, 2u, &alias_count) !=
            XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD ||
        entry_count != 0u || alias_count != 0u ||
        entries[0].identifier != 123u ||
        aliases[0].mapped_selector_address != 456u)
        return 1;
    return 0;
}

int main(void) {
    int result = test_cross_image_interning_and_alias_lookup();
    if (result != 0) return 10 + result;
    result = test_capacity_and_malformed_input_are_atomic();
    if (result != 0) return 20 + result;
    result = test_duplicate_alias_conflict_rejected();
    if (result != 0) return 30 + result;
    result = test_overlapping_outputs_rejected();
    if (result != 0) return 40 + result;
    puts("XB9_122_CROSS_IMAGE_SELECTOR_NAME_INTERNING_OK");
    puts("XB9_122_MAPPED_SELECTOR_ALIAS_TO_CANONICAL_ID_OK");
    puts("XB9_122_CAPACITY_MALFORMED_AND_ALIAS_CONFLICT_REJECTED_OK");
    result = test_selrefs_extend_the_method_selector_pool();
    if (result != 0) return 50 + result;
    result = test_selrefs_extension_is_atomic();
    if (result != 0) return 60 + result;
    puts("XB9_123_SELREF_ADDRESSES_JOIN_CANONICAL_SELECTOR_IDS_OK");
    puts("XB9_123_SELREF_POOL_EXTENSION_FAILS_ATOMICALLY_OK");
    return 0;
}
