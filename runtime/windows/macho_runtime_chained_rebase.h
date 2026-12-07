#ifndef XCODEBRIDGE_MACHO_RUNTIME_CHAINED_REBASE_H
#define XCODEBRIDGE_MACHO_RUNTIME_CHAINED_REBASE_H

#include "macho_dylib_runtime_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Apply validated same-image format-6 chained rebases to one mapped MH_DYLIB.
 * The entire chain is decoded and every target/destination is staged before
 * any memory protection change or pointer write. Chained bind sites are
 * deliberately rejected by this stage.
 */
int xb_macho_apply_chained_rebases(
    xb_macho_dylib_runtime_image *runtime_image);

#ifdef __cplusplus
}
#endif

#endif
