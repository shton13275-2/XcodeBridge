#ifndef XB9_SYSV_AMD64_STACK_AREA_H
#define XB9_SYSV_AMD64_STACK_AREA_H
#include "sysv_amd64_argument_planner.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct xb9_sysv_amd64_stack_argument_placement {
    size_t argument_index;
    size_t stack_offset;
    size_t stack_size;
    size_t stack_alignment;
} xb9_sysv_amd64_stack_argument_placement;

typedef struct xb9_sysv_amd64_stack_area {
    size_t size;
    size_t alignment;
    size_t stack_argument_count;
} xb9_sysv_amd64_stack_area;

typedef enum xb9_sysv_amd64_stack_area_status {
    XB9_SYSV_AMD64_STACK_AREA_OK = 0,
    XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT,
    XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT_PLAN,
    XB9_SYSV_AMD64_STACK_AREA_BUFFER_TOO_SMALL,
    XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW
} xb9_sysv_amd64_stack_area_status;

/* Layout one XB9-99 plan per source-level parameter. Register-resident
 * arguments are skipped. Stack arguments are placed at increasing addresses
 * in declaration order. Each offset respects its own alignment; the base
 * alignment is at least 16 and is raised to the largest stack argument
 * alignment (for example, 32 for an AVX vector).
 *
 * The placement array contains only stack arguments and preserves each
 * original argument index. A NULL placement array is valid only if no stack
 * argument exists. out_placement_count and out_area are required.
 *
 * Validation and all size arithmetic finish before outputs are written.
 * On error, outputs and input plans are unchanged. Input and output memory
 * ranges must not overlap. */
xb9_sysv_amd64_stack_area_status xb9_sysv_amd64_layout_stack_arguments(
    const xb9_sysv_amd64_argument_plan *argument_plans,
    size_t argument_count,
    xb9_sysv_amd64_stack_argument_placement *out_placements,
    size_t placement_capacity,
    size_t *out_placement_count,
    xb9_sysv_amd64_stack_area *out_area);

const char *xb9_sysv_amd64_stack_area_status_name(
    xb9_sysv_amd64_stack_area_status status);

#ifdef __cplusplus
}
#endif
#endif
