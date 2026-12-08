#include "sysv_amd64_win64_invoke.h"

#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(uintptr_t) == 8u,
               "XB9 Win64 dispatcher requires 64-bit pointers");
_Static_assert(offsetof(xb9_sysv_amd64_win64_call_frame, integer_registers) == 0u,
               "Win64 dispatcher integer register offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_win64_call_frame, sse_registers) == 32u,
               "Win64 dispatcher XMM register offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_win64_call_frame, stack_arguments) == 144u,
               "Win64 dispatcher stack argument offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_win64_return_snapshot, integer_rdx) == 8u,
               "Win64 dispatcher SysV RDX staging offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_win64_return_snapshot, sse_xmm0) == 16u,
               "Win64 dispatcher result XMM0 offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_win64_return_snapshot, sse_xmm1) == 32u,
               "Win64 dispatcher SysV XMM1 staging offset changed");
_Static_assert(sizeof(xb9_sysv_amd64_win64_return_snapshot) == 48u,
               "Win64 dispatcher return snapshot size changed");

extern void xb9_sysv_amd64_win64_invoke_frame_asm(
    xb9_sysv_amd64_win64_target target,
    const xb9_sysv_amd64_win64_call_frame *frame,
    xb9_sysv_amd64_win64_return_snapshot *out_result);

xb9_sysv_amd64_win64_invoke_status xb9_sysv_amd64_win64_invoke_frame(
    xb9_sysv_amd64_win64_target target,
    const xb9_sysv_amd64_win64_call_frame *frame,
    xb9_sysv_amd64_win64_return_snapshot *out_result) {
    size_t expected_stack_bytes, index;

    if (target == NULL || frame == NULL || out_result == NULL)
        return XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_ARGUMENT;

    if (frame->argument_count > XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS ||
        frame->indirect_storage_bytes >
            XB9_SYSV_AMD64_WIN64_MAX_INDIRECT_BYTES)
        return XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME;

    expected_stack_bytes =
        frame->argument_count > XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS
            ? (frame->argument_count -
               XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS) * 8u
            : 0u;
    if (frame->stack_argument_bytes != expected_stack_bytes ||
        frame->stack_argument_bytes >
            XB9_SYSV_AMD64_WIN64_MAX_STACK_ARGUMENT_BYTES ||
        (frame->stack_argument_bytes & 7u) != 0u)
        return XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME;

    for (index = 0u; index < frame->argument_count; ++index) {
        uint8_t transport = frame->argument_transport[index];
        if (transport < XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER ||
            transport > XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_INDIRECT ||
            frame->source_argument_was_stack[index] > 1u)
            return XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME;
        if (index < XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS) {
            if (transport == XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_VALUE ||
                transport == XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_INDIRECT)
                return XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME;
        } else {
            if (transport == XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER ||
                transport == XB9_SYSV_AMD64_WIN64_TRANSPORT_SSE_REGISTER ||
                transport == XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT)
                return XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME;
        }
    }

    out_result->integer_rdx = 0u;
    memset(out_result->sse_xmm1, 0, sizeof(out_result->sse_xmm1));
    xb9_sysv_amd64_win64_invoke_frame_asm(target, frame, out_result);
    return XB9_SYSV_AMD64_WIN64_INVOKE_OK;
}

const char *xb9_sysv_amd64_win64_invoke_status_name(
    xb9_sysv_amd64_win64_invoke_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_WIN64_INVOKE_OK: return "ok";
    case XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_ARGUMENT:
        return "invalid-argument";
    case XB9_SYSV_AMD64_WIN64_INVOKE_INVALID_FRAME:
        return "invalid-frame";
    default: return "unknown";
    }
}
