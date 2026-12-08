#ifndef XB9_SYSV_AMD64_ENTRY_CAPTURE_H
#define XB9_SYSV_AMD64_ENTRY_CAPTURE_H

#include "sysv_amd64_win64_invoke.h"

#if defined(__clang__) || defined(__GNUC__)
#define XB9_SYSV_ABI __attribute__((sysv_abi))
#else
#define XB9_SYSV_ABI
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_SYSV_AMD64_ENTRY_MAX_ARGUMENT_BYTES 256u
#define XB9_SYSV_AMD64_ENTRY_TLS_NESTING_LIMIT 8u

typedef struct xb9_sysv_amd64_entry_register_snapshot {
    /* SysV order: RDI, RSI, RDX, RCX, R8, R9. */
    uintptr_t integer_registers[XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS];
    /* XMM0..XMM7, low 128 bits. AVX/YMM argument capture is not enabled. */
    _Alignas(16) unsigned char sse_registers
        [XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS][16u];
    /* Points to the first incoming stack argument at original RSP + 8. */
    const unsigned char *incoming_stack_arguments;
} xb9_sysv_amd64_entry_register_snapshot;

typedef enum xb9_sysv_amd64_entry_capture_status {
    XB9_SYSV_AMD64_ENTRY_CAPTURE_OK = 0,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_SIGNATURE,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_RETURN,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_MATERIALIZATION_FAILED,
    XB9_SYSV_AMD64_ENTRY_CAPTURE_DISPATCH_FAILED
} xb9_sysv_amd64_entry_capture_status;

/* Caller-owned context. The gateway writes the live incoming register and
 * stack snapshot into the first member before calling the Win64 C helper.
 * The metadata arrays must remain valid and immutable for the duration of
 * each call. One context may not be used concurrently or reentrantly.
 *
 * Each source argument is limited to 256 bytes. XMM/YMM values wider than
 * 128 bits are rejected in this first live-capture milestone. */
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4324)
#endif
typedef struct xb9_sysv_amd64_entry_context {
    xb9_sysv_amd64_entry_register_snapshot incoming;
    xb9_sysv_amd64_win64_target target;
    const xb9_sysv_amd64_classification *classifications;
    const xb9_sysv_amd64_argument_plan *argument_plans;
    const xb9_sysv_amd64_stack_argument_placement *stack_placements;
    size_t stack_placement_count;
    const xb9_sysv_amd64_signature_plan *signature;
    const xb9_sysv_amd64_classification *return_classification;
    const xb9_sysv_amd64_win64_value_kind *value_kinds;
    size_t argument_count;
    _Alignas(32) unsigned char argument_bytes
        [XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS]
        [XB9_SYSV_AMD64_ENTRY_MAX_ARGUMENT_BYTES];
    _Alignas(32) xb9_sysv_amd64_win64_call_frame win64_frame;
    xb9_sysv_amd64_win64_return_snapshot result;
    /* Up to 256-byte SysV MEMORY-class return copied from Win64 hidden sret. */
    _Alignas(32) unsigned char win64_return_storage[
        XB9_SYSV_AMD64_ENTRY_MAX_ARGUMENT_BYTES];
    uint8_t win64_uses_hidden_result_pointer;
    uint8_t sysv_uses_hidden_result_pointer;
    xb9_sysv_amd64_entry_capture_status status;
} xb9_sysv_amd64_entry_context;
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

/* Immutable, caller-owned per-symbol ABI metadata. Every pointer in this
 * descriptor must remain valid until its generated entry thunk is destroyed.
 * The live gateway uses a per-thread context stack, so one binding and one
 * thunk may be called concurrently and recursively. */
typedef struct xb9_sysv_amd64_entry_binding {
    xb9_sysv_amd64_win64_target target;
    const xb9_sysv_amd64_classification *classifications;
    const xb9_sysv_amd64_argument_plan *argument_plans;
    const xb9_sysv_amd64_stack_argument_placement *stack_placements;
    size_t stack_placement_count;
    const xb9_sysv_amd64_signature_plan *signature;
    const xb9_sysv_amd64_classification *return_classification;
    const xb9_sysv_amd64_win64_value_kind *value_kinds;
    size_t argument_count;
} xb9_sysv_amd64_entry_binding;

/* Initialize a context for one fixed guest signature and Win64 target.
 * stack_placements contains the compact XB9-100 placements for stack args.
 * A NULL return classification means void. The live path also supports a
 * 16-byte SSE+INTEGER aggregate returned by Win64 sret and SysV XMM0/RAX. */
xb9_sysv_amd64_entry_capture_status xb9_sysv_amd64_entry_context_initialize(
    xb9_sysv_amd64_entry_context *context,
    xb9_sysv_amd64_win64_target target,
    const xb9_sysv_amd64_classification *classifications,
    const xb9_sysv_amd64_argument_plan *argument_plans,
    const xb9_sysv_amd64_stack_argument_placement *stack_placements,
    size_t stack_placement_count,
    const xb9_sysv_amd64_signature_plan *signature,
    const xb9_sysv_amd64_classification *return_classification,
    const xb9_sysv_amd64_win64_value_kind *value_kinds,
    size_t argument_count);

/* SysV entry contract: R10 points to an initialized context. All ordinary
 * SysV argument registers and incoming stack slots are captured before any
 * helper call. Scalar results return in RAX/XMM0; the supported mixed
 * aggregate result returns its eightbytes in XMM0 and RAX. */
uintptr_t XB9_SYSV_ABI xb9_sysv_amd64_sysv_entry_gateway(void);

/* Validate immutable metadata before embedding its address in a thunk stub. */
xb9_sysv_amd64_entry_capture_status xb9_sysv_amd64_entry_binding_validate(
    const xb9_sysv_amd64_entry_binding *binding);

/* Called by the TLS-backed assembly gateway. Each thread receives up to
 * XB9_SYSV_AMD64_ENTRY_TLS_NESTING_LIMIT independent contexts. */
void xb9_sysv_amd64_tls_capture_and_invoke(
    const xb9_sysv_amd64_entry_binding *binding,
    const xb9_sysv_amd64_entry_register_snapshot *incoming,
    xb9_sysv_amd64_win64_return_snapshot *out_result);

/* SysV entry contract: R10 points to an immutable entry binding. The gateway
 * captures live arguments, borrows a thread-local reentrant context, invokes
 * the Win64 target, and returns the supported scalar or mixed aggregate
 * result in the matching SysV register bank(s). */
uintptr_t XB9_SYSV_ABI xb9_sysv_amd64_sysv_tls_entry_gateway(void);

const char *xb9_sysv_amd64_entry_capture_status_name(
    xb9_sysv_amd64_entry_capture_status status);

#ifdef __cplusplus
}
#endif

#endif
