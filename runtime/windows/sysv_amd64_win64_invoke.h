#ifndef XB9_SYSV_AMD64_WIN64_INVOKE_H
#define XB9_SYSV_AMD64_WIN64_INVOKE_H

#include "sysv_amd64_win64_call_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*xb9_sysv_amd64_win64_target)(void);

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4324)
#endif
typedef struct xb9_sysv_amd64_win64_return_snapshot {
    uintptr_t integer_rax;
    /* Staging slot for SysV's second INTEGER-class aggregate return word. */
    uintptr_t integer_rdx;
    _Alignas(16) unsigned char sse_xmm0[16u];
    /* Staging slot for SysV's second SSE-class aggregate return register. */
    _Alignas(16) unsigned char sse_xmm1[16u];
} xb9_sysv_amd64_win64_return_snapshot;
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

typedef enum xb9_sysv_amd64_win64_invoke_status {
    XB9_SYSV_AMD64_WIN64_INVOKE_OK = 0,
    XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME
} xb9_sysv_amd64_win64_invoke_status;

/* Invoke one ordinary Win64 x64 target using a previously materialized frame.
 * The target must use the default Windows x64 calling convention, must not
 * throw across this assembly boundary, and must not require a hidden result
 * pointer. Both RAX and the low 128 bits of XMM0 are captured raw; the caller
 * interprets the register that matches its return classification.
 *
 * The frame must remain at a stable address for the duration of the call.
 * The result snapshot is unchanged on validation failure. */
xb9_sysv_amd64_win64_invoke_status xb9_sysv_amd64_win64_invoke_frame(
    xb9_sysv_amd64_win64_target target,
    const xb9_sysv_amd64_win64_call_frame *frame,
    xb9_sysv_amd64_win64_return_snapshot *out_result);

const char *xb9_sysv_amd64_win64_invoke_status_name(
    xb9_sysv_amd64_win64_invoke_status status);

#ifdef __cplusplus
}
#endif

#endif
