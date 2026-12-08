#ifndef XB9_SYSV_AMD64_ARGUMENT_PLANNER_H
#define XB9_SYSV_AMD64_ARGUMENT_PLANNER_H

#include "sysv_amd64_aggregate_classifier.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS 6u
#define XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS 8u

typedef enum xb9_sysv_amd64_argument_location_kind {
    XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE = 0,
    XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER,
    XB9_SYSV_AMD64_ARGUMENT_LOCATION_STACK
} xb9_sysv_amd64_argument_location_kind;

typedef enum xb9_sysv_amd64_argument_register_bank {
    XB9_SYSV_AMD64_ARGUMENT_BANK_NONE = 0,
    XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER,
    XB9_SYSV_AMD64_ARGUMENT_BANK_SSE
} xb9_sysv_amd64_argument_register_bank;

/* INTEGER bank indices map to RDI, RSI, RDX, RCX, R8, R9.
 * SSE bank indices map to XMM0..XMM7 (or the corresponding YMM register
 * when register_width_bytes is 32). */
typedef struct xb9_sysv_amd64_argument_state {
    uint8_t integer_registers_used;
    uint8_t sse_registers_used;
} xb9_sysv_amd64_argument_state;

typedef struct xb9_sysv_amd64_argument_location {
    xb9_sysv_amd64_eightbyte_class eightbyte_class;
    xb9_sysv_amd64_argument_location_kind kind;
    xb9_sysv_amd64_argument_register_bank bank;
    uint8_t register_index;
    /* Eightbyte lane within one vector register: 0..3. */
    uint8_t register_lane;
    uint8_t register_width_bytes;
} xb9_sysv_amd64_argument_location;

typedef struct xb9_sysv_amd64_argument_plan {
    uint8_t is_stack;
    uint8_t eightbyte_count;
    size_t stack_size;
    size_t stack_alignment;
    xb9_sysv_amd64_argument_location
        locations[XB9_SYSV_AMD64_MAX_EIGHTBYTES];
} xb9_sysv_amd64_argument_plan;

typedef enum xb9_sysv_amd64_argument_planner_status {
    XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK = 0,
    XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION,
    XB9_SYSV_AMD64_ARGUMENT_PLANNER_SIZE_OVERFLOW
} xb9_sysv_amd64_argument_planner_status;

/* Place one argument using the current signature-wide register state.
 *
 * An argument is allocated atomically: if any INTEGER or SSE register needed
 * by the argument is unavailable, the entire argument is assigned to memory
 * and neither register counter is consumed. SSEUP lanes share the preceding
 * SSE register and do not consume another register.
 *
 * The stack_size is rounded up to an eight-byte slot. stack_alignment is at
 * least eight and preserves the type's declared alignment. The function
 * reports per-argument stack requirements; the caller is responsible for
 * laying out the complete outgoing stack argument area.
 *
 * On error, both inout_state and out_plan remain unchanged.
 */
xb9_sysv_amd64_argument_planner_status xb9_sysv_amd64_plan_argument(
    const xb9_sysv_amd64_classification *classification,
    xb9_sysv_amd64_argument_state *inout_state,
    xb9_sysv_amd64_argument_plan *out_plan);

const char *xb9_sysv_amd64_argument_planner_status_name(
    xb9_sysv_amd64_argument_planner_status status);

#ifdef __cplusplus
}
#endif

#endif
