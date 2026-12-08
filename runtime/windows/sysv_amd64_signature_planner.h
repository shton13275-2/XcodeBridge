#ifndef XB9_SYSV_AMD64_SIGNATURE_PLANNER_H
#define XB9_SYSV_AMD64_SIGNATURE_PLANNER_H
#include "sysv_amd64_stack_area.h"
#ifdef __cplusplus
extern "C" {
#endif

#define XB9_SYSV_AMD64_INTEGER_RETURN_REGISTERS 2u
#define XB9_SYSV_AMD64_SSE_RETURN_REGISTERS 2u

typedef enum xb9_sysv_amd64_return_location_kind {
    XB9_SYSV_AMD64_RETURN_LOCATION_NONE = 0,
    XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER,
    XB9_SYSV_AMD64_RETURN_LOCATION_MEMORY
} xb9_sysv_amd64_return_location_kind;

typedef enum xb9_sysv_amd64_return_register_bank {
    XB9_SYSV_AMD64_RETURN_BANK_NONE = 0,
    XB9_SYSV_AMD64_RETURN_BANK_INTEGER,
    XB9_SYSV_AMD64_RETURN_BANK_SSE
} xb9_sysv_amd64_return_register_bank;

typedef struct xb9_sysv_amd64_return_location {
    xb9_sysv_amd64_eightbyte_class eightbyte_class;
    xb9_sysv_amd64_return_location_kind kind;
    xb9_sysv_amd64_return_register_bank bank;
    /* INTEGER: 0=RAX, 1=RDX. SSE: 0=XMM0/YMM0, 1=XMM1/YMM1. */
    uint8_t register_index;
    uint8_t register_lane;
    uint8_t register_width_bytes;
} xb9_sysv_amd64_return_location;

typedef struct xb9_sysv_amd64_return_plan {
    uint8_t has_value;
    uint8_t is_memory;
    uint8_t has_hidden_result_pointer;
    uint8_t eightbyte_count;
    uint8_t hidden_result_pointer_return_register_is_rax;
    xb9_sysv_amd64_return_location
        locations[XB9_SYSV_AMD64_MAX_EIGHTBYTES];
} xb9_sysv_amd64_return_plan;

typedef struct xb9_sysv_amd64_signature_plan {
    size_t argument_count;
    xb9_sysv_amd64_argument_state argument_registers_used;
    xb9_sysv_amd64_stack_area stack_area;
    xb9_sysv_amd64_return_plan result;
    /* Hidden result pointer is passed in INTEGER argument register index 0. */
    uint8_t hidden_result_pointer_argument_register_index;
} xb9_sysv_amd64_signature_plan;

typedef enum xb9_sysv_amd64_signature_planner_status {
    XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK = 0,
    XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION,
    XB9_SYSV_AMD64_SIGNATURE_PLANNER_BUFFER_TOO_SMALL,
    XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW
} xb9_sysv_amd64_signature_planner_status;

/* Plan one complete SysV AMD64 function signature.
 * A NULL return_classification represents a void return. A MEMORY-class
 * result reserves RDI for a hidden result pointer before user arguments are
 * assigned; the same pointer is returned in RAX.
 *
 * out_argument_plans receives one entry per source-level argument.
 * out_stack_placements contains only stack arguments and retains their
 * original argument indices. The stack area is aligned to at least 16 bytes
 * and to any larger stack-argument alignment.
 *
 * All outputs are required except out_argument_plans when argument_count is
 * zero and out_stack_placements when no arguments spill. On error every
 * output remains unchanged. Inputs must remain immutable during the call;
 * input and output ranges must not overlap.
 */
xb9_sysv_amd64_signature_planner_status xb9_sysv_amd64_plan_signature(
    const xb9_sysv_amd64_classification *argument_classifications,
    size_t argument_count,
    const xb9_sysv_amd64_classification *return_classification,
    xb9_sysv_amd64_argument_plan *out_argument_plans,
    size_t argument_plan_capacity,
    xb9_sysv_amd64_stack_argument_placement *out_stack_placements,
    size_t stack_placement_capacity,
    size_t *out_stack_placement_count,
    xb9_sysv_amd64_signature_plan *out_signature_plan);

const char *xb9_sysv_amd64_signature_planner_status_name(
    xb9_sysv_amd64_signature_planner_status status);
#ifdef __cplusplus
}
#endif
#endif
