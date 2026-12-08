#include "sysv_amd64_stack_area.h"
#include <stdint.h>

static int xb9_stack_is_power_of_two(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static int xb9_stack_align_up(size_t value, size_t alignment, size_t *out) {
    size_t mask;
    if (out == NULL || !xb9_stack_is_power_of_two(alignment)) return 0;
    mask = alignment - 1u;
    if (value > SIZE_MAX - mask) return 0;
    *out = (value + mask) & ~mask;
    return 1;
}

static int xb9_stack_plan_is_valid(
    const xb9_sysv_amd64_argument_plan *plan) {
    size_t index;
    if (plan == NULL || plan->is_stack > 1u ||
        plan->eightbyte_count == 0u ||
        plan->eightbyte_count > XB9_SYSV_AMD64_MAX_EIGHTBYTES)
        return 0;

    if (plan->is_stack) {
        if (plan->stack_size == 0u || (plan->stack_size % 8u) != 0u ||
            plan->stack_alignment < 8u ||
            !xb9_stack_is_power_of_two(plan->stack_alignment))
            return 0;
        for (index = 0u; index < plan->eightbyte_count; ++index) {
            const xb9_sysv_amd64_argument_location *location =
                &plan->locations[index];
            if (location->eightbyte_class > XB9_SYSV_AMD64_CLASS_MEMORY)
                return 0;
            if (location->eightbyte_class == XB9_SYSV_AMD64_CLASS_NO_CLASS) {
                if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE ||
                    location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_NONE)
                    return 0;
            } else if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_STACK ||
                       location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_NONE) {
                return 0;
            }
        }
        return 1;
    }

    if (plan->stack_size != 0u || plan->stack_alignment != 0u) return 0;
    for (index = 0u; index < plan->eightbyte_count; ++index) {
        const xb9_sysv_amd64_argument_location *location =
            &plan->locations[index];
        switch (location->eightbyte_class) {
        case XB9_SYSV_AMD64_CLASS_NO_CLASS:
            if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE ||
                location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_NONE)
                return 0;
            break;
        case XB9_SYSV_AMD64_CLASS_INTEGER:
            if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER ||
                location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER ||
                location->register_index >=
                    XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS)
                return 0;
            break;
        case XB9_SYSV_AMD64_CLASS_SSE:
        case XB9_SYSV_AMD64_CLASS_SSEUP:
            if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER ||
                location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_SSE ||
                location->register_index >=
                    XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS)
                return 0;
            break;
        case XB9_SYSV_AMD64_CLASS_MEMORY:
        default:
            return 0;
        }
    }
    return 1;
}

xb9_sysv_amd64_stack_area_status xb9_sysv_amd64_layout_stack_arguments(
    const xb9_sysv_amd64_argument_plan *argument_plans,
    size_t argument_count,
    xb9_sysv_amd64_stack_argument_placement *out_placements,
    size_t placement_capacity,
    size_t *out_placement_count,
    xb9_sysv_amd64_stack_area *out_area) {
    size_t index, stack_count = 0u, cursor = 0u;
    size_t area_alignment = 16u, area_size = 0u;

    if ((argument_count != 0u && argument_plans == NULL) ||
        out_placement_count == NULL || out_area == NULL)
        return XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT;

    /* Pass one validates every plan and calculates the full area. */
    for (index = 0u; index < argument_count; ++index) {
        const xb9_sysv_amd64_argument_plan *plan = &argument_plans[index];
        size_t aligned_cursor;
        if (!xb9_stack_plan_is_valid(plan))
            return XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT_PLAN;
        if (!plan->is_stack) continue;

        if (plan->stack_alignment > area_alignment)
            area_alignment = plan->stack_alignment;
        if (!xb9_stack_align_up(cursor, plan->stack_alignment,
                                &aligned_cursor))
            return XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW;
        if (aligned_cursor > SIZE_MAX - plan->stack_size)
            return XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW;
        cursor = aligned_cursor + plan->stack_size;
        if (stack_count == SIZE_MAX)
            return XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW;
        ++stack_count;
    }

    if (stack_count > placement_capacity ||
        (stack_count != 0u && out_placements == NULL))
        return XB9_SYSV_AMD64_STACK_AREA_BUFFER_TOO_SMALL;
    if (!xb9_stack_align_up(cursor, area_alignment, &area_size))
        return XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW;

    /* Pass two publishes placements only after all validation has passed. */
    cursor = 0u;
    stack_count = 0u;
    for (index = 0u; index < argument_count; ++index) {
        const xb9_sysv_amd64_argument_plan *plan = &argument_plans[index];
        size_t aligned_cursor;
        if (!plan->is_stack) continue;
        (void)xb9_stack_align_up(cursor, plan->stack_alignment,
                                 &aligned_cursor);
        out_placements[stack_count].argument_index = index;
        out_placements[stack_count].stack_offset = aligned_cursor;
        out_placements[stack_count].stack_size = plan->stack_size;
        out_placements[stack_count].stack_alignment = plan->stack_alignment;
        cursor = aligned_cursor + plan->stack_size;
        ++stack_count;
    }

    out_area->size = area_size;
    out_area->alignment = area_alignment;
    out_area->stack_argument_count = stack_count;
    *out_placement_count = stack_count;
    return XB9_SYSV_AMD64_STACK_AREA_OK;
}

const char *xb9_sysv_amd64_stack_area_status_name(
    xb9_sysv_amd64_stack_area_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_STACK_AREA_OK: return "ok";
    case XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT: return "invalid-argument";
    case XB9_SYSV_AMD64_STACK_AREA_INVALID_ARGUMENT_PLAN:
        return "invalid-argument-plan";
    case XB9_SYSV_AMD64_STACK_AREA_BUFFER_TOO_SMALL: return "buffer-too-small";
    case XB9_SYSV_AMD64_STACK_AREA_SIZE_OVERFLOW: return "size-overflow";
    default: return "unknown";
    }
}
