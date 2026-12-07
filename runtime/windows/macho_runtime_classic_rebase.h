#ifndef XCODEBRIDGE_MACHO_RUNTIME_CLASSIC_REBASE_H
#define XCODEBRIDGE_MACHO_RUNTIME_CLASSIC_REBASE_H

#include "macho_dylib_runtime_adapter.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Apply the validated classic pointer rebase stream to one mapped MH_DYLIB.
 * All targets and destinations are staged before the first write. */
int xb_macho_apply_classic_rebases(
    xb_macho_dylib_runtime_image *runtime_image);

#ifdef __cplusplus
}
#endif

#endif
