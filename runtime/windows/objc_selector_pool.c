#include "objc_selector_pool.h"

#include <stdlib.h>
#include <string.h>

static int xb9_selector_valid_name(
    const char *name, size_t capacity, size_t *out_length) {
    const char *end;
    if (name == NULL || out_length == NULL) return 0;
    end = (const char *)memchr(name, '\0', capacity);
    if (end == NULL) return 0;
    *out_length = (size_t)(end - name);
    return *out_length != 0u;
}

static int xb9_selector_ranges_overlap(
    const void *left, size_t left_size,
    const void *right, size_t right_size) {
    uintptr_t left_address, right_address;
    if (left_size == 0u || right_size == 0u) return 0;
    if (left == NULL || right == NULL) return 1;
    left_address = (uintptr_t)left;
    right_address = (uintptr_t)right;
    if (left_size > UINTPTR_MAX - left_address ||
        right_size > UINTPTR_MAX - right_address)
        return 1;
    return left_address < right_address + right_size &&
           right_address < left_address + left_size;
}

static size_t xb9_selector_find_name(
    const xb9_objc_selector_entry *entries,
    size_t entry_count,
    const char *name) {
    size_t i;
    for (i = 0u; i < entry_count; ++i) {
        if (strcmp(entries[i].name, name) == 0) return i;
    }
    return SIZE_MAX;
}

static size_t xb9_selector_find_alias(
    const xb9_objc_selector_alias *aliases,
    size_t alias_count,
    uintptr_t address) {
    size_t i;
    for (i = 0u; i < alias_count; ++i) {
        if (aliases[i].mapped_selector_address == address) return i;
    }
    return SIZE_MAX;
}

xb9_objc_selector_pool_status xb9_objc_selector_pool_build(
    const xb9_objc_runtime_method_candidate *methods,
    size_t method_count,
    xb9_objc_selector_entry *out_entries,
    size_t entry_capacity,
    size_t *out_entry_count,
    xb9_objc_selector_alias *out_aliases,
    size_t alias_capacity,
    size_t *out_alias_count) {
    xb9_objc_selector_entry *staged_entries = NULL;
    xb9_objc_selector_alias *staged_aliases = NULL;
    size_t staged_entry_count = 0u, staged_alias_count = 0u, i;
    xb9_objc_selector_pool_status status = XB9_OBJC_SELECTOR_POOL_OK;

    if (out_entry_count == NULL || out_alias_count == NULL)
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;
    if ((method_count != 0u && methods == NULL) ||
        (entry_capacity != 0u && out_entries == NULL) ||
        (alias_capacity != 0u && out_aliases == NULL) ||
        entry_capacity > XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES ||
        alias_capacity > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES ||
        method_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES)
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;
    if (out_entry_count == out_alias_count ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            out_alias_count, sizeof(*out_alias_count)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            out_entries, entry_capacity * sizeof(*out_entries)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            out_aliases, alias_capacity * sizeof(*out_aliases)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            out_entries, entry_capacity * sizeof(*out_entries)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            out_aliases, alias_capacity * sizeof(*out_aliases)) ||
        xb9_selector_ranges_overlap(
            out_entries, entry_capacity * sizeof(*out_entries),
            out_aliases, alias_capacity * sizeof(*out_aliases)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            methods, method_count * sizeof(*methods)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            methods, method_count * sizeof(*methods)))
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;

    *out_entry_count = 0u;
    *out_alias_count = 0u;
    if (method_count == 0u)
        return XB9_OBJC_SELECTOR_POOL_OK;

    staged_entries = (xb9_objc_selector_entry *)calloc(
        method_count, sizeof(*staged_entries));
    staged_aliases = (xb9_objc_selector_alias *)calloc(
        method_count, sizeof(*staged_aliases));
    if (staged_entries == NULL || staged_aliases == NULL) {
        status = XB9_OBJC_SELECTOR_POOL_ALLOCATION_FAILED;
        goto cleanup;
    }

    for (i = 0u; i < method_count; ++i) {
        const xb9_objc_runtime_method_candidate *method = &methods[i];
        size_t name_length, entry_index, alias_index;
        xb9_objc_selector_id identifier;

        if (method->selector_host_address == 0u ||
            !xb9_selector_valid_name(
                method->selector, XB9_OBJC_METADATA_NAME_CAPACITY,
                &name_length)) {
            status = XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD;
            goto cleanup;
        }
        if (memcmp(
                (const void *)method->selector_host_address,
                method->selector, name_length + 1u) != 0) {
            status = XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD;
            goto cleanup;
        }

        entry_index = xb9_selector_find_name(
            staged_entries, staged_entry_count, method->selector);
        if (entry_index == SIZE_MAX) {
            if (staged_entry_count >= entry_capacity ||
                staged_entry_count >= XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES) {
                status = XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED;
                goto cleanup;
            }
            entry_index = staged_entry_count++;
            identifier = (xb9_objc_selector_id)entry_index + 1u;
            staged_entries[entry_index].identifier = identifier;
            staged_entries[entry_index].canonical_host_address =
                method->selector_host_address;
            memcpy(staged_entries[entry_index].name,
                   method->selector, name_length + 1u);
        } else {
            identifier = staged_entries[entry_index].identifier;
        }

        alias_index = xb9_selector_find_alias(
            staged_aliases, staged_alias_count,
            method->selector_host_address);
        if (alias_index != SIZE_MAX) {
            if (staged_aliases[alias_index].identifier != identifier) {
                status = XB9_OBJC_SELECTOR_POOL_ALIAS_COLLISION;
                goto cleanup;
            }
        } else {
            if (staged_alias_count >= alias_capacity ||
                staged_alias_count >= XB9_OBJC_SELECTOR_POOL_MAX_ALIASES) {
                status = XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED;
                goto cleanup;
            }
            staged_aliases[staged_alias_count].mapped_selector_address =
                method->selector_host_address;
            staged_aliases[staged_alias_count].identifier = identifier;
            ++staged_alias_count;
        }
    }

    if (staged_entry_count != 0u)
        memcpy(out_entries, staged_entries,
               staged_entry_count * sizeof(*staged_entries));
    if (staged_alias_count != 0u)
        memcpy(out_aliases, staged_aliases,
               staged_alias_count * sizeof(*staged_aliases));
    *out_entry_count = staged_entry_count;
    *out_alias_count = staged_alias_count;

cleanup:
    free(staged_entries);
    free(staged_aliases);
    return status;
}

xb9_objc_selector_pool_status xb9_objc_selector_pool_resolve(
    const xb9_objc_selector_alias *aliases,
    size_t alias_count,
    uintptr_t mapped_selector_address,
    xb9_objc_selector_id *out_identifier) {
    size_t i, match_count = 0u;
    xb9_objc_selector_id match = 0u;
    if (out_identifier == NULL || mapped_selector_address == 0u ||
        (alias_count != 0u && aliases == NULL) ||
        alias_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES)
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;
    *out_identifier = 0u;
    for (i = 0u; i < alias_count; ++i) {
        if (aliases[i].mapped_selector_address == mapped_selector_address) {
            if (aliases[i].identifier == 0u ||
                (match_count != 0u && aliases[i].identifier != match))
                return XB9_OBJC_SELECTOR_POOL_ALIAS_COLLISION;
            match = aliases[i].identifier;
            ++match_count;
        }
    }
    if (match_count == 0u) return XB9_OBJC_SELECTOR_POOL_NOT_FOUND;
    *out_identifier = match;
    return XB9_OBJC_SELECTOR_POOL_OK;
}

const char *xb9_objc_selector_pool_status_name(
    xb9_objc_selector_pool_status status) {
    switch (status) {
    case XB9_OBJC_SELECTOR_POOL_OK: return "ok";
    case XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD: return "malformed_method";
    case XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED: return "capacity_exceeded";
    case XB9_OBJC_SELECTOR_POOL_ALIAS_COLLISION: return "alias_collision";
    case XB9_OBJC_SELECTOR_POOL_NOT_FOUND: return "not_found";
    case XB9_OBJC_SELECTOR_POOL_ALLOCATION_FAILED: return "allocation_failed";
    default: return "unknown";
    }
}


xb9_objc_selector_pool_status xb9_objc_selector_pool_build_with_selrefs(
    const xb9_objc_runtime_method_candidate *methods,
    size_t method_count,
    const xb9_objc_runtime_selref_candidate *selrefs,
    size_t selref_count,
    xb9_objc_selector_entry *out_entries,
    size_t entry_capacity,
    size_t *out_entry_count,
    xb9_objc_selector_alias *out_aliases,
    size_t alias_capacity,
    size_t *out_alias_count) {
    xb9_objc_selector_entry *staged_entries = NULL;
    xb9_objc_selector_alias *staged_aliases = NULL;
    size_t staged_entry_count = 0u, staged_alias_count = 0u, index;
    xb9_objc_selector_pool_status status;

    if (out_entry_count == NULL || out_alias_count == NULL)
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;
    if ((method_count != 0u && methods == NULL) ||
        (selref_count != 0u && selrefs == NULL) ||
        (entry_capacity != 0u && out_entries == NULL) ||
        (alias_capacity != 0u && out_aliases == NULL) ||
        method_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES ||
        selref_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES ||
        method_count > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES - selref_count ||
        entry_capacity > XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES ||
        alias_capacity > XB9_OBJC_SELECTOR_POOL_MAX_ALIASES ||
        entry_capacity > SIZE_MAX / sizeof(*staged_entries) ||
        alias_capacity > SIZE_MAX / sizeof(*staged_aliases))
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;

    if (out_entry_count == out_alias_count ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            out_alias_count, sizeof(*out_alias_count)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            out_entries, entry_capacity * sizeof(*out_entries)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            out_aliases, alias_capacity * sizeof(*out_aliases)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            out_entries, entry_capacity * sizeof(*out_entries)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            out_aliases, alias_capacity * sizeof(*out_aliases)) ||
        xb9_selector_ranges_overlap(
            out_entries, entry_capacity * sizeof(*out_entries),
            out_aliases, alias_capacity * sizeof(*out_aliases)) ||
        xb9_selector_ranges_overlap(
            out_entries, entry_capacity * sizeof(*out_entries),
            methods, method_count * sizeof(*methods)) ||
        xb9_selector_ranges_overlap(
            out_aliases, alias_capacity * sizeof(*out_aliases),
            methods, method_count * sizeof(*methods)) ||
        xb9_selector_ranges_overlap(
            out_entries, entry_capacity * sizeof(*out_entries),
            selrefs, selref_count * sizeof(*selrefs)) ||
        xb9_selector_ranges_overlap(
            out_aliases, alias_capacity * sizeof(*out_aliases),
            selrefs, selref_count * sizeof(*selrefs)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            methods, method_count * sizeof(*methods)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            methods, method_count * sizeof(*methods)) ||
        xb9_selector_ranges_overlap(
            out_entry_count, sizeof(*out_entry_count),
            selrefs, selref_count * sizeof(*selrefs)) ||
        xb9_selector_ranges_overlap(
            out_alias_count, sizeof(*out_alias_count),
            selrefs, selref_count * sizeof(*selrefs)))
        return XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT;

    *out_entry_count = 0u;
    *out_alias_count = 0u;
    staged_entries = (xb9_objc_selector_entry *)calloc(
        entry_capacity == 0u ? 1u : entry_capacity,
        sizeof(*staged_entries));
    staged_aliases = (xb9_objc_selector_alias *)calloc(
        alias_capacity == 0u ? 1u : alias_capacity,
        sizeof(*staged_aliases));
    if (staged_entries == NULL || staged_aliases == NULL) {
        status = XB9_OBJC_SELECTOR_POOL_ALLOCATION_FAILED;
        goto cleanup_with_selrefs;
    }

    status = xb9_objc_selector_pool_build(
        methods, method_count, staged_entries, entry_capacity,
        &staged_entry_count, staged_aliases, alias_capacity,
        &staged_alias_count);
    if (status != XB9_OBJC_SELECTOR_POOL_OK)
        goto cleanup_with_selrefs;

    for (index = 0u; index < selref_count; ++index) {
        const xb9_objc_runtime_selref_candidate *selref = &selrefs[index];
        size_t name_length, entry_index, alias_index;
        uint64_t slot_value = 0u;
        xb9_objc_selector_id identifier;

        if (selref->slot_host_address == 0u ||
            (selref->slot_host_address & (uintptr_t)7u) != 0u ||
            selref->selector_host_address == 0u ||
            !xb9_selector_valid_name(
                selref->selector, XB9_OBJC_METADATA_NAME_CAPACITY,
                &name_length)) {
            status = XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD;
            goto cleanup_with_selrefs;
        }
        memcpy(&slot_value, (const void *)selref->slot_host_address,
               sizeof(slot_value));
        if (slot_value != (uint64_t)selref->selector_host_address ||
            memcmp((const void *)selref->selector_host_address,
                   selref->selector, name_length + 1u) != 0) {
            status = XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD;
            goto cleanup_with_selrefs;
        }

        entry_index = xb9_selector_find_name(
            staged_entries, staged_entry_count, selref->selector);
        if (entry_index == SIZE_MAX) {
            if (staged_entry_count >= entry_capacity ||
                staged_entry_count >= XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES) {
                status = XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED;
                goto cleanup_with_selrefs;
            }
            entry_index = staged_entry_count++;
            identifier = (xb9_objc_selector_id)entry_index + 1u;
            staged_entries[entry_index].identifier = identifier;
            staged_entries[entry_index].canonical_host_address =
                selref->selector_host_address;
            memcpy(staged_entries[entry_index].name,
                   selref->selector, name_length + 1u);
        } else {
            identifier = staged_entries[entry_index].identifier;
        }

        alias_index = xb9_selector_find_alias(
            staged_aliases, staged_alias_count,
            selref->selector_host_address);
        if (alias_index != SIZE_MAX) {
            if (staged_aliases[alias_index].identifier != identifier) {
                status = XB9_OBJC_SELECTOR_POOL_ALIAS_COLLISION;
                goto cleanup_with_selrefs;
            }
        } else {
            if (staged_alias_count >= alias_capacity ||
                staged_alias_count >= XB9_OBJC_SELECTOR_POOL_MAX_ALIASES) {
                status = XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED;
                goto cleanup_with_selrefs;
            }
            staged_aliases[staged_alias_count].mapped_selector_address =
                selref->selector_host_address;
            staged_aliases[staged_alias_count].identifier = identifier;
            ++staged_alias_count;
        }
    }

    if (staged_entry_count != 0u)
        memcpy(out_entries, staged_entries,
               staged_entry_count * sizeof(*staged_entries));
    if (staged_alias_count != 0u)
        memcpy(out_aliases, staged_aliases,
               staged_alias_count * sizeof(*staged_aliases));
    *out_entry_count = staged_entry_count;
    *out_alias_count = staged_alias_count;
    status = XB9_OBJC_SELECTOR_POOL_OK;

cleanup_with_selrefs:
    free(staged_entries);
    free(staged_aliases);
    return status;
}
