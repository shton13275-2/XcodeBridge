#ifndef XCODEBRIDGE_MACHO_RUNTIME_CHAINED_REBASE_H
#define XCODEBRIDGE_MACHO_RUNTIME_CHAINED_REBASE_H

#include "macho_dylib_runtime_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Apply validated same-image format-6 chained rebases to one mapped MH_DYLIB.
 * Bind intents are validated and skipped here; the chained-bind runtime stage
 * resolves and applies them after rebasing and before classic binding.
 */
int xb_macho_apply_chained_rebases(
    xb_macho_dylib_runtime_image *runtime_image);

#ifdef __cplusplus
}
#endif

#endif
