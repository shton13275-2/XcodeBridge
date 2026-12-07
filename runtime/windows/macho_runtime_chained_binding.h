#ifndef XCODEBRIDGE_MACHO_RUNTIME_CHAINED_BINDING_H
#define XCODEBRIDGE_MACHO_RUNTIME_CHAINED_BINDING_H

#include "macho_runtime_classic_binding.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Resolve and apply supported x86_64 format-6 chained imports for one mapped
 * dylib. Ordinal zero resolves against the importing image; positive ordinals
 * resolve against the exact dependency at ordinal-1 in its discovery record.
 * All symbols, addends, destinations, and values are validated before writes.
 */
int xb_macho_bind_chained_runtime_image(
    void *operation_context,
    uint32_t image_index,
    const xb_macho_runtime_image_spec *spec,
    void *image_handle);

#ifdef __cplusplus
}
#endif

#endif
