#ifndef XB9_OBJC_SELECTOR_POOL_H
#define XB9_OBJC_SELECTOR_POOL_H

#include "objc_runtime_registration_plan.h"
#include "objc_selrefs_plan.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_OBJC_SELECTOR_POOL_MAX_ENTRIES 8192u
#define XB9_OBJC_SELECTOR_POOL_MAX_ALIASES 16384u

typedef uint64_t xb9_objc_selector_id;

typedef struct xb9_objc_selector_entry {
    xb9_objc_selector_id identifier;
    uintptr_t canonical_host_address;
    char name[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_selector_entry;

/* Every mapped address at which a guest SEL may appear maps to one canonical
 * selector identifier. Equal names share an identifier across images. */
typedef struct xb9_objc_selector_alias {
    uintptr_t mapped_selector_address;
    xb9_objc_selector_id identifier;
} xb9_objc_selector_alias;

typedef enum xb9_objc_selector_pool_status {
    XB9_OBJC_SELECTOR_POOL_OK = 0,
    XB9_OBJC_SELECTOR_POOL_INVALID_ARGUMENT,
    XB9_OBJC_SELECTOR_POOL_MALFORMED_METHOD,
    XB9_OBJC_SELECTOR_POOL_CAPACITY_EXCEEDED,
    XB9_OBJC_SELECTOR_POOL_ALIAS_COLLISION,
    XB9_OBJC_SELECTOR_POOL_NOT_FOUND,
    XB9_OBJC_SELECTOR_POOL_ALLOCATION_FAILED
} xb9_objc_selector_pool_status;

/*
 * Intern method selectors from a successful XB9-121 candidate plan.
 * Selector names are canonicalized by exact byte spelling, while every
 * mapped selector-string address is retained as an alias to its canonical ID.
 * This lets the dispatch layer normalize SEL values originating in different
 * Mach-O images without rewriting __objc_selrefs during this phase.
 *
 * Output arrays are staged and copied only after the entire pool validates.
 */
xb9_objc_selector_pool_status xb9_objc_selector_pool_build(
    const xb9_objc_runtime_method_candidate *methods,
    size_t method_count,
    xb9_objc_selector_entry *out_entries,
    size_t entry_capacity,
    size_t *out_entry_count,
    xb9_objc_selector_alias *out_aliases,
    size_t alias_capacity,
    size_t *out_alias_count);

/*
 * Build the method-list selector pool and add every validated __objc_selrefs
 * target as another address alias. A selector referenced only by selrefs is
 * interned as a new entry. The selref pointer slot itself is metadata; the
 * SEL value represented by that slot is selector_host_address.
 */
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
    size_t *out_alias_count);

/* Resolve one mapped SEL/string address to its canonical identifier. */
xb9_objc_selector_pool_status xb9_objc_selector_pool_resolve(
    const xb9_objc_selector_alias *aliases,
    size_t alias_count,
    uintptr_t mapped_selector_address,
    xb9_objc_selector_id *out_identifier);

const char *xb9_objc_selector_pool_status_name(
    xb9_objc_selector_pool_status status);

#ifdef __cplusplus
}
#endif

#endif
