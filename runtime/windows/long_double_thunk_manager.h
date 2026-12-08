#ifndef XB9_LONG_DOUBLE_THUNK_MANAGER_H
#define XB9_LONG_DOUBLE_THUNK_MANAGER_H

#include <stddef.h>

/* The manager only stores and embeds the callback address in generated
 * machine code. On MSVC x64, __cdecl denotes the native Microsoft x64 ABI.
 * Clang/GCC builds retain the explicit ms_abi type used by the adapter. */
#if defined(_MSC_VER) && !defined(__clang__)
typedef double (__cdecl *xb9_long_double_win64_callback)(double value);
#else
#include "long_double_callback_bridge.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xb9_long_double_thunk_status {
    XB9_LONG_DOUBLE_THUNK_OK = 0,
    XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT = 1,
    XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED = 2,
    XB9_LONG_DOUBLE_THUNK_PROTECTION_FAILED = 3,
    XB9_LONG_DOUBLE_THUNK_CACHE_FLUSH_FAILED = 4,
    XB9_LONG_DOUBLE_THUNK_RELEASE_FAILED = 5,
    XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM = 6
} xb9_long_double_thunk_status;

/* Owns one generated entry point. Treat this as move-only: do not copy a
 * live descriptor, and destroy it only after every import using entry_point
 * has been unbound or its image has been unloaded. */
typedef struct xb9_long_double_sysv_ext80_thunk {
    void *entry_point;
    void *allocation_base;
    size_t allocation_size;
} xb9_long_double_sysv_ext80_thunk;

/* Create a SysV ext80 long double(long double) guest entry point that calls
 * exactly the supplied Win64 double(double) callback. The generated stub is
 * writable only while initialized, then changed to PAGE_EXECUTE_READ before
 * the entry point is published. */
xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_create(
    xb9_long_double_win64_callback callback,
    xb9_long_double_sysv_ext80_thunk *out_thunk);

/* Release the generated code page. An all-zero descriptor is accepted and
 * remains all-zero, making cleanup paths safely repeatable. */
xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_destroy(
    xb9_long_double_sysv_ext80_thunk *thunk);

const char *xb9_long_double_thunk_status_name(
    xb9_long_double_thunk_status status);

#ifdef __cplusplus
}
#endif

#endif
