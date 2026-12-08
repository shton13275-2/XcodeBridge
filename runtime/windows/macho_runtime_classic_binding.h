#ifndef XCODEBRIDGE_MACHO_RUNTIME_CLASSIC_BINDING_H
#define XCODEBRIDGE_MACHO_RUNTIME_CLASSIC_BINDING_H

#include <stddef.h>
#include <stdint.h>

#include "macho_dylib_runtime_adapter.h"
#include "macho_import_bridge.h"
#include "macho_runtime_dependency_discovery.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xb_macho_classic_binding_image {
    uint32_t discovery_image_index;
    const xb_macho_runtime_discovered_image *discovery_image;
    xb_macho_dylib_runtime_image *runtime_image;
} xb_macho_classic_binding_image;

typedef struct xb_macho_classic_binding_context {
    const xb_macho_classic_binding_image *images;
    size_t image_count;
    const xb_macho_import_bridge_registry *bridge_registry;
} xb_macho_classic_binding_context;

/*
 * Runtime-transaction bind callback for a deliberately narrow classic dyld
 * subset. It accepts LC_DYLD_INFO[_ONLY] with only the regular pointer bind
 * stream, resolves each positive dependency ordinal against that exact
 * discovered dylib, and applies the batch to already-mapped images.
 *
 * Exports are read from bounded LC_SYMTAB N_SECT|N_EXT entries first, then
 * from a bounded export trie when no matching symbol-table entry exists.
 * Only regular non-absolute export terminals are accepted. This callback
 * applies classic pointer rebases before processing its regular bind stream.
 * The higher-level dylib runtime adapter applies supported format-6 chained
 * rebases and chained import binds before calling this callback. Weak/lazy
 * bind, special ordinals, threaded, and non-pointer classic bind modes remain
 * unsupported here.
 *
 * operation_context is an xb_macho_classic_binding_context supplied by the
 * dependency-mapping transaction. An image with no regular bind stream may
 * be accepted without a context; an image with binds may not.
 */
/*
 * Resolve a regular symbol in an already mapped image.
 * Returns 1 for a usable address, 0 when absent, and -1 when malformed or
 * ambiguous. Shared by classic and chained import binding.
 */
int xb_macho_find_runtime_export(
    const xb_macho_dylib_runtime_image *runtime_image,
    const char *requested_name,
    uint64_t *out_address);

int xb_macho_bind_classic_runtime_image(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void *image_handle);

#ifdef __cplusplus
}
#endif

#endif
