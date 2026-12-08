#ifndef XB9_LONG_DOUBLE_THUNK_MANAGER_H
#define XB9_LONG_DOUBLE_THUNK_MANAGER_H

#include <stddef.h>
#include <stdint.h>

#include "sysv_amd64_entry_capture.h"

/* Exact 16-byte aggregate used by XB9-95. The field order is part of the ABI:
 * SysV classifies the first eightbyte as SSE and the second as INTEGER. */
typedef struct xb9_sysv_mixed_aggregate_argument {
    double floating;
    uintptr_t integer;
} xb9_sysv_mixed_aggregate_argument;

/* The manager only stores and embeds the callback address in generated
 * machine code. On MSVC x64, __cdecl denotes the native Microsoft x64 ABI.
 * Clang/GCC builds retain the explicit ms_abi type used by the adapter. */
#if defined(_MSC_VER) && !defined(__clang__)
typedef double (__cdecl *xb9_long_double_win64_callback)(double value);
typedef uintptr_t (__cdecl *xb9_sysv_pointer_unary_win64_callback)(
    uintptr_t value);
typedef uintptr_t (__cdecl *xb9_sysv_pointer_binary_win64_callback)(
    uintptr_t first, uintptr_t second);
typedef uintptr_t (__cdecl *xb9_sysv_pointer_quad_win64_callback)(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth);
typedef uintptr_t (__cdecl *xb9_sysv_pointer_septenary_win64_callback)(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh);
typedef uintptr_t (__cdecl *xb9_sysv_pointer_double_pointer_win64_callback)(
    uintptr_t first, double second, uintptr_t third);
typedef uintptr_t (__cdecl *xb9_sysv_mixed_aggregate_win64_callback)(
    xb9_sysv_mixed_aggregate_argument value);
typedef xb9_sysv_mixed_aggregate_argument (__cdecl
    *xb9_sysv_mixed_aggregate_return_win64_callback)(void);
typedef xb9_sysv_mixed_aggregate_argument (__cdecl
    *xb9_sysv_mixed_aggregate_roundtrip_win64_callback)(
        xb9_sysv_mixed_aggregate_argument value);
#else
#include "long_double_callback_bridge.h"
typedef uintptr_t (XB9_WIN64_ABI *xb9_sysv_pointer_unary_win64_callback)(
    uintptr_t value);
typedef uintptr_t (XB9_WIN64_ABI *xb9_sysv_pointer_binary_win64_callback)(
    uintptr_t first, uintptr_t second);
typedef uintptr_t (XB9_WIN64_ABI *xb9_sysv_pointer_quad_win64_callback)(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth);
typedef uintptr_t (XB9_WIN64_ABI *xb9_sysv_pointer_septenary_win64_callback)(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh);
typedef uintptr_t (XB9_WIN64_ABI *xb9_sysv_pointer_double_pointer_win64_callback)(
    uintptr_t first, double second, uintptr_t third);
typedef uintptr_t (XB9_WIN64_ABI *xb9_sysv_mixed_aggregate_win64_callback)(
    xb9_sysv_mixed_aggregate_argument value);
typedef xb9_sysv_mixed_aggregate_argument (XB9_WIN64_ABI
    *xb9_sysv_mixed_aggregate_return_win64_callback)(void);
typedef xb9_sysv_mixed_aggregate_argument (XB9_WIN64_ABI
    *xb9_sysv_mixed_aggregate_roundtrip_win64_callback)(
        xb9_sysv_mixed_aggregate_argument value);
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

/* Same owned page descriptor, used for SysV uintptr_t(uintptr_t) guest
 * entry points which dispatch to Win64 uintptr_t(uintptr_t) callbacks. */
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_pointer_unary_thunk;
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_pointer_binary_thunk;
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_pointer_quad_thunk;
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_pointer_septenary_thunk;
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_pointer_double_pointer_thunk;
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_mixed_aggregate_thunk;
typedef xb9_long_double_sysv_ext80_thunk
    xb9_sysv_mixed_aggregate_return_thunk;
typedef xb9_long_double_sysv_ext80_thunk
    xb9_sysv_mixed_aggregate_roundtrip_thunk;
typedef xb9_long_double_sysv_ext80_thunk xb9_sysv_amd64_entry_thunk;

/* Create a SysV ext80 long double(long double) guest entry point that calls
 * exactly the supplied Win64 double(double) callback. The generated stub is
 * writable only while initialized, then changed to PAGE_EXECUTE_READ before
 * the entry point is published. */
xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_create(
    xb9_long_double_win64_callback callback,
    xb9_long_double_sysv_ext80_thunk *out_thunk);

/* Create a SysV AMD64 uintptr_t(uintptr_t) guest thunk. The generated entry
 * moves RDI to the Win64 RCX argument register through a shared gateway. */
xb9_long_double_thunk_status
xb9_sysv_pointer_unary_thunk_create(
    xb9_sysv_pointer_unary_win64_callback callback,
    xb9_sysv_pointer_unary_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_pointer_unary_thunk_destroy(
    xb9_sysv_pointer_unary_thunk *thunk);

/* SysV AMD64 uintptr_t(uintptr_t, uintptr_t) -> Win64 callback thunk.
 * Guest RDI/RSI are translated to Win64 RCX/RDX. */
xb9_long_double_thunk_status
xb9_sysv_pointer_binary_thunk_create(
    xb9_sysv_pointer_binary_win64_callback callback,
    xb9_sysv_pointer_binary_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_pointer_binary_thunk_destroy(
    xb9_sysv_pointer_binary_thunk *thunk);

/* SysV RDI/RSI/RDX/RCX -> Win64 RCX/RDX/R8/R9. */
xb9_long_double_thunk_status
xb9_sysv_pointer_quad_thunk_create(
    xb9_sysv_pointer_quad_win64_callback callback,
    xb9_sysv_pointer_quad_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_pointer_quad_thunk_destroy(
    xb9_sysv_pointer_quad_thunk *thunk);

/* SysV seven-pointer-argument guest to Win64 callback. Guest args 1-6 are
 * in RDI/RSI/RDX/RCX/R8/R9 and arg 7 is at entry RSP+8. Win64 args 5-7 are
 * written to the outgoing stack after the 32-byte shadow area. */
xb9_long_double_thunk_status
xb9_sysv_pointer_septenary_thunk_create(
    xb9_sysv_pointer_septenary_win64_callback callback,
    xb9_sysv_pointer_septenary_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_pointer_septenary_thunk_destroy(
    xb9_sysv_pointer_septenary_thunk *thunk);

/* SysV uintptr_t(uintptr_t, double, uintptr_t) -> Win64 callback.
 * SysV uses RDI/XMM0/RSI; Win64 uses RCX/XMM1/R8 by argument position. */
xb9_long_double_thunk_status
xb9_sysv_pointer_double_pointer_thunk_create(
    xb9_sysv_pointer_double_pointer_win64_callback callback,
    xb9_sysv_pointer_double_pointer_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_pointer_double_pointer_thunk_destroy(
    xb9_sysv_pointer_double_pointer_thunk *thunk);

/* XB9-95: uintptr_t(struct { double floating; uintptr_t integer; }) callback.
 * SysV passes the aggregate in XMM0 + RDI (SSE/INTEGER classes); Win64 passes
 * this 16-byte aggregate indirectly. The gateway builds a 16-byte-aligned,
 * call-scoped Win64 temporary and passes its address in RCX. */
xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_thunk_create(
    xb9_sysv_mixed_aggregate_win64_callback callback,
    xb9_sysv_mixed_aggregate_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_thunk_destroy(
    xb9_sysv_mixed_aggregate_thunk *thunk);

/* XB9-96: return struct { double floating; uintptr_t integer; } from a Win64
 * callback through the SysV result registers XMM0 + RAX. Win64 writes the
 * 16-byte result through its hidden RCX result pointer; the gateway creates
 * an aligned call-scoped buffer, then loads its fields into SysV registers. */
xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_return_thunk_create(
    xb9_sysv_mixed_aggregate_return_win64_callback callback,
    xb9_sysv_mixed_aggregate_return_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_return_thunk_destroy(
    xb9_sysv_mixed_aggregate_return_thunk *thunk);

/* XB9-97: one exact 16-byte SSE+INTEGER aggregate argument and return.
 * SysV passes the argument in XMM0+RDI and returns in XMM0+RAX. The Win64
 * callback receives an indirect argument pointer in RDX and hidden result
 * pointer in RCX; both call-scoped buffers are owned by the gateway frame. */
xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_roundtrip_thunk_create(
    xb9_sysv_mixed_aggregate_roundtrip_win64_callback callback,
    xb9_sysv_mixed_aggregate_roundtrip_thunk *out_thunk);

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_roundtrip_thunk_destroy(
    xb9_sysv_mixed_aggregate_roundtrip_thunk *thunk);

/* Create one generic, signature-described SysV -> Win64 entry thunk.
 * The generated stub embeds a pointer to immutable entry_binding metadata
 * and enters a TLS-backed gateway. The binding and all metadata it references
 * must outlive the thunk and every mapped image that contains its address.
 * The TLS gateway supports concurrent calls from different threads and
 * recursive calls up to XB9_SYSV_AMD64_ENTRY_TLS_NESTING_LIMIT per thread. */
xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_create(
    const xb9_sysv_amd64_entry_binding *binding,
    xb9_sysv_amd64_entry_thunk *out_thunk);

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_destroy(
    xb9_sysv_amd64_entry_thunk *thunk);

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
