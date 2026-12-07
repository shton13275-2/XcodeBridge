#ifndef XCODEBRIDGE_MACHO_DYLIB_RUNTIME_ADAPTER_H
#define XCODEBRIDGE_MACHO_DYLIB_RUNTIME_ADAPTER_H

/*
 * Bridge the bounded MH_DYLIB mapper into the generic runtime transaction.
 * Dependency declarations are retained as metadata. The runtime adapter
 * supports narrow LC_DYLD_INFO classic pointer-rebase and classic-bind subsets
 * documented by the runtime_classic_rebase and runtime_classic_binding headers.
 * The mapper preflights restricted format-6 chained fixups. The runtime
 * adapter applies same-image chained rebases transactionally; images with
 * pending chained bind sites are refused until binding support is implemented.
 */
#include <stddef.h>
#include <stdint.h>

#include "macho_dylib_image_mapper.h"
#include "macho_runtime_transaction.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xb_macho_dylib_runtime_image {
    const uint8_t *file_bytes;
    size_t file_size;
    xb_macho_dylib_image_plan validated_plan;
    xb_macho_mapped_dylib mapped_image;
    int chained_rebases_applied;
    int chained_binds_applied;
} xb_macho_dylib_runtime_image;

/*
 * Validate and retain a plan before calling xb_macho_run_load_transaction.
 * The context must not already own a mapped image. The caller owns the file
 * bytes and must keep them alive and immutable for the transaction.
 */
xb_macho_dylib_map_status xb_macho_dylib_runtime_image_prepare(
    xb_macho_dylib_runtime_image *image,
    const uint8_t *file_bytes,
    size_t file_size);

/* Release the image reservation owned by this runtime context. */
int xb_macho_dylib_runtime_image_release(
    xb_macho_dylib_runtime_image *image);

/* Returns callbacks suitable for xb_macho_run_load_transaction. */
const xb_macho_runtime_ops *xb_macho_dylib_runtime_adapter_ops(void);

#ifdef __cplusplus
}
#endif

#endif
