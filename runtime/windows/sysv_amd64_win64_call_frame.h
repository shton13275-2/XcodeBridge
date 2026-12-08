#ifndef XB9_SYSV_AMD64_WIN64_CALL_FRAME_H
#define XB9_SYSV_AMD64_WIN64_CALL_FRAME_H

#include "sysv_amd64_signature_planner.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS 4u
#define XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS 16u
#define XB9_SYSV_AMD64_WIN64_MAX_STACK_ARGUMENT_BYTES 96u
#define XB9_SYSV_AMD64_WIN64_MAX_INDIRECT_BYTES 2048u
#define XB9_SYSV_AMD64_WIN64_INDIRECT_ALIGNMENT 32u

typedef enum xb9_sysv_amd64_win64_value_kind {
    XB9_SYSV_AMD64_WIN64_VALUE_INTEGER = 0,
    XB9_SYSV_AMD64_WIN64_VALUE_FLOAT32,
    XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64,
    XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE,
    XB9_SYSV_AMD64_WIN64_VALUE_VECTOR
} xb9_sysv_amd64_win64_value_kind;

/* A normalized byte snapshot of one source-level argument. The snapshot
 * contains the complete in-memory value, regardless of whether SysV passed
 * the original argument in registers or on its incoming stack. */
typedef struct xb9_sysv_amd64_win64_argument_value {
    const void *bytes;
    size_t byte_count;
    size_t alignment;
    xb9_sysv_amd64_win64_value_kind kind;
} xb9_sysv_amd64_win64_argument_value;

typedef enum xb9_sysv_amd64_win64_argument_transport {
    XB9_SYSV_AMD64_WIN64_TRANSPORT_NONE = 0,
    XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER,
    XB9_SYSV_AMD64_WIN64_TRANSPORT_SSE_REGISTER,
    XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_VALUE,
    XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT,
    XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_INDIRECT
} xb9_sysv_amd64_win64_argument_transport;

/* This is a staging image, not the live Windows stack frame. Integer and
 * XMM arrays represent the first four positional Win64 argument registers.
 * stack_arguments contains only arguments after position four; the assembly
 * caller is responsible for reserving the 32-byte Win64 shadow area.
 *
 * The object must remain at the same address from construction through the
 * eventual call because indirect argument registers/slots point into its
 * indirect_storage member. */
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4324)
#endif
typedef struct xb9_sysv_amd64_win64_call_frame {
    uintptr_t integer_registers[XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS];
    _Alignas(16) unsigned char sse_registers
        [XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS][16u];
    uint8_t argument_transport[XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS];
    uint8_t source_argument_was_stack[XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS];
    size_t argument_count;
    size_t stack_argument_bytes;
    unsigned char stack_arguments
        [XB9_SYSV_AMD64_WIN64_MAX_STACK_ARGUMENT_BYTES];
    size_t indirect_storage_bytes;
    _Alignas(XB9_SYSV_AMD64_WIN64_INDIRECT_ALIGNMENT) unsigned char
        indirect_storage[XB9_SYSV_AMD64_WIN64_MAX_INDIRECT_BYTES];
} xb9_sysv_amd64_win64_call_frame;
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

typedef enum xb9_sysv_amd64_win64_call_frame_status {
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK = 0,
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_SIGNATURE_PLAN,
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE,
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_STORAGE_EXHAUSTED,
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_SIZE_OVERFLOW,
    XB9_SYSV_AMD64_WIN64_CALL_FRAME_UNSUPPORTED_POINTER_WIDTH
} xb9_sysv_amd64_win64_call_frame_status;

/* Convert normalized argument snapshots plus the XB9-101 SysV signature
 * plan into the positional Win64 register/stack staging image.
 *
 * Win64 scalar floating-point arguments use XMM[position]. Integer values
 * and by-value aggregates of size 1, 2, 4, or 8 use the matching integer
 * register/stack slot. Other aggregates and vectors are copied into aligned
 * temporary storage and passed by pointer.
 *
 * The argument snapshots and all input plans must remain immutable during
 * this call. Input ranges must not overlap out_frame. out_frame is unchanged
 * on every reported error. Keep out_frame at a stable address until the
 * eventual Win64 call has returned.
 *
 * This routine materializes argument data only. It does not read live guest
 * registers, emit machine code, invoke the target, or translate return values.
 */
xb9_sysv_amd64_win64_call_frame_status
xb9_sysv_amd64_build_win64_call_frame(
    const xb9_sysv_amd64_argument_plan *sysv_argument_plans,
    const xb9_sysv_amd64_classification *sysv_argument_classifications,
    const xb9_sysv_amd64_signature_plan *sysv_signature,
    const xb9_sysv_amd64_win64_argument_value *arguments,
    size_t argument_count,
    xb9_sysv_amd64_win64_call_frame *out_frame);

/* Win64 hidden-result variant: RCX receives hidden_result_buffer and source
 * arguments shift by one positional slot. The buffer must live through call. */
xb9_sysv_amd64_win64_call_frame_status
xb9_sysv_amd64_build_win64_call_frame_with_hidden_result(
    const xb9_sysv_amd64_argument_plan *sysv_argument_plans,
    const xb9_sysv_amd64_classification *sysv_argument_classifications,
    const xb9_sysv_amd64_signature_plan *sysv_signature,
    const xb9_sysv_amd64_win64_argument_value *arguments,
    size_t argument_count,
    void *hidden_result_buffer,
    xb9_sysv_amd64_win64_call_frame *out_frame);

const char *xb9_sysv_amd64_win64_call_frame_status_name(
    xb9_sysv_amd64_win64_call_frame_status status);

#ifdef __cplusplus
}
#endif

#endif
