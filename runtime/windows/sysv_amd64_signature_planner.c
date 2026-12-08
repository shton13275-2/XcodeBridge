#include "sysv_amd64_signature_planner.h"
#include <stdint.h>
#include <string.h>

static int xb9_signature_is_power_of_two(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static int xb9_signature_align_up(size_t value, size_t alignment, size_t *out) {
    size_t mask;
    if (out == NULL || !xb9_signature_is_power_of_two(alignment)) return 0;
    mask = alignment - 1u;
    if (value > SIZE_MAX - mask) return 0;
    *out = (value + mask) & ~mask;
    return 1;
}

static int xb9_signature_validate_classification(
    const xb9_sysv_amd64_classification *classification) {
    size_t expected_count, index;
    if (classification == NULL || classification->type_size == 0u ||
        !xb9_signature_is_power_of_two(classification->type_alignment) ||
        classification->is_memory > 1u)
        return 0;
    expected_count = 1u + ((classification->type_size - 1u) / 8u);
    if (expected_count > XB9_SYSV_AMD64_MAX_EIGHTBYTES)
        expected_count = XB9_SYSV_AMD64_MAX_EIGHTBYTES;
    if (classification->eightbyte_count != expected_count) return 0;

    for (index = 0u; index < expected_count; ++index) {
        xb9_sysv_amd64_eightbyte_class cls = classification->eightbytes[index];
        if (classification->is_memory) {
            if (cls != XB9_SYSV_AMD64_CLASS_MEMORY) return 0;
            continue;
        }
        if (cls < XB9_SYSV_AMD64_CLASS_NO_CLASS ||
            cls > XB9_SYSV_AMD64_CLASS_SSEUP ||
            cls == XB9_SYSV_AMD64_CLASS_MEMORY)
            return 0;
        if (cls == XB9_SYSV_AMD64_CLASS_SSEUP) {
            if (index == 0u) return 0;
            if (classification->eightbytes[index - 1u] !=
                    XB9_SYSV_AMD64_CLASS_SSE &&
                classification->eightbytes[index - 1u] !=
                    XB9_SYSV_AMD64_CLASS_SSEUP)
                return 0;
        }
    }
    return 1;
}

static xb9_sysv_amd64_signature_planner_status xb9_signature_plan_result(
    const xb9_sysv_amd64_classification *classification,
    xb9_sysv_amd64_return_plan *out) {
    xb9_sysv_amd64_return_plan plan;
    size_t index, integer_used = 0u, sse_used = 0u;
    size_t active_sse_first = 0u;
    uint8_t active_sse_register = 0u, active_sse_lane = 0u;
    int have_active_sse = 0;
    memset(&plan, 0, sizeof(plan));
    if (classification == NULL) {
        *out = plan;
        return XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK;
    }
    if (!xb9_signature_validate_classification(classification))
        return XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION;

    plan.has_value = 1u;
    plan.eightbyte_count = classification->eightbyte_count;
    plan.is_memory = classification->is_memory;
    if (classification->is_memory) {
        plan.has_hidden_result_pointer = 1u;
        plan.hidden_result_pointer_return_register_is_rax = 1u;
        for (index = 0u; index < classification->eightbyte_count; ++index) {
            plan.locations[index].eightbyte_class = XB9_SYSV_AMD64_CLASS_MEMORY;
            plan.locations[index].kind = XB9_SYSV_AMD64_RETURN_LOCATION_MEMORY;
            plan.locations[index].bank = XB9_SYSV_AMD64_RETURN_BANK_NONE;
        }
        *out = plan;
        return XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK;
    }

    for (index = 0u; index < classification->eightbyte_count; ++index) {
        xb9_sysv_amd64_return_location *location = &plan.locations[index];
        xb9_sysv_amd64_eightbyte_class cls = classification->eightbytes[index];
        location->eightbyte_class = cls;
        if (cls == XB9_SYSV_AMD64_CLASS_NO_CLASS) {
            location->kind = XB9_SYSV_AMD64_RETURN_LOCATION_NONE;
            continue;
        }
        location->kind = XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER;
        if (cls == XB9_SYSV_AMD64_CLASS_INTEGER) {
            if (integer_used >= XB9_SYSV_AMD64_INTEGER_RETURN_REGISTERS)
                return XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION;
            location->bank = XB9_SYSV_AMD64_RETURN_BANK_INTEGER;
            location->register_index = (uint8_t)integer_used++;
            have_active_sse = 0;
            continue;
        }
        if (cls == XB9_SYSV_AMD64_CLASS_SSE) {
            if (sse_used >= XB9_SYSV_AMD64_SSE_RETURN_REGISTERS)
                return XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION;
            location->bank = XB9_SYSV_AMD64_RETURN_BANK_SSE;
            location->register_index = (uint8_t)sse_used++;
            location->register_lane = 0u;
            location->register_width_bytes = 16u;
            active_sse_first = index;
            active_sse_register = location->register_index;
            active_sse_lane = 0u;
            have_active_sse = 1;
            continue;
        }
        if (cls == XB9_SYSV_AMD64_CLASS_SSEUP) {
            if (!have_active_sse || active_sse_lane >= 3u)
                return XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION;
            active_sse_lane++;
            location->bank = XB9_SYSV_AMD64_RETURN_BANK_SSE;
            location->register_index = active_sse_register;
            location->register_lane = active_sse_lane;
            location->register_width_bytes =
                active_sse_lane >= 2u ? 32u : 16u;
            for (size_t prior = active_sse_first; prior <= index; ++prior)
                plan.locations[prior].register_width_bytes =
                    location->register_width_bytes;
        }
    }
    *out = plan;
    return XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK;
}

xb9_sysv_amd64_signature_planner_status xb9_sysv_amd64_plan_signature(
    const xb9_sysv_amd64_classification *argument_classifications,
    size_t argument_count,
    const xb9_sysv_amd64_classification *return_classification,
    xb9_sysv_amd64_argument_plan *out_argument_plans,
    size_t argument_plan_capacity,
    xb9_sysv_amd64_stack_argument_placement *out_stack_placements,
    size_t stack_placement_capacity,
    size_t *out_stack_placement_count,
    xb9_sysv_amd64_signature_plan *out_signature_plan) {
    xb9_sysv_amd64_signature_plan summary;
    xb9_sysv_amd64_argument_state state = {0u, 0u};
    xb9_sysv_amd64_return_plan result_plan;
    size_t index, stack_count = 0u, stack_cursor = 0u;
    size_t stack_alignment = 16u, stack_size = 0u;
    xb9_sysv_amd64_signature_planner_status result_status;

    if ((argument_count != 0u && argument_classifications == NULL) ||
        (argument_count != 0u && out_argument_plans == NULL) ||
        out_stack_placement_count == NULL || out_signature_plan == NULL)
        return XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_ARGUMENT;

    result_status = xb9_signature_plan_result(return_classification, &result_plan);
    if (result_status != XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK)
        return result_status;
    if (result_plan.has_hidden_result_pointer) state.integer_registers_used = 1u;

    /* Preflight computes all placements before publishing any output. */
    for (index = 0u; index < argument_count; ++index) {
        xb9_sysv_amd64_argument_plan plan;
        xb9_sysv_amd64_argument_planner_status plan_status;
        size_t aligned_cursor;
        plan_status = xb9_sysv_amd64_plan_argument(
            &argument_classifications[index], &state, &plan);
        if (plan_status != XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK) {
            if (plan_status == XB9_SYSV_AMD64_ARGUMENT_PLANNER_SIZE_OVERFLOW)
                return XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW;
            return XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION;
        }
        if (!plan.is_stack) continue;
        if (plan.stack_alignment > stack_alignment)
            stack_alignment = plan.stack_alignment;
        if (!xb9_signature_align_up(stack_cursor, plan.stack_alignment,
                                    &aligned_cursor))
            return XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW;
        if (aligned_cursor > SIZE_MAX - plan.stack_size)
            return XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW;
        stack_cursor = aligned_cursor + plan.stack_size;
        if (stack_count == SIZE_MAX)
            return XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW;
        ++stack_count;
    }

    if (argument_plan_capacity < argument_count ||
        stack_placement_capacity < stack_count ||
        (stack_count != 0u && out_stack_placements == NULL))
        return XB9_SYSV_AMD64_SIGNATURE_PLANNER_BUFFER_TOO_SMALL;
    if (!xb9_signature_align_up(stack_cursor, stack_alignment, &stack_size))
        return XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW;

    memset(&summary, 0, sizeof(summary));
    summary.argument_count = argument_count;
    summary.argument_registers_used = state;
    summary.stack_area.size = stack_size;
    summary.stack_area.alignment = stack_alignment;
    summary.stack_area.stack_argument_count = stack_count;
    summary.result = result_plan;
    summary.hidden_result_pointer_argument_register_index = 0u;

    /* Commit pass repeats deterministic planning after successful preflight. */
    state.integer_registers_used =
        result_plan.has_hidden_result_pointer ? 1u : 0u;
    state.sse_registers_used = 0u;
    stack_cursor = 0u;
    stack_count = 0u;
    for (index = 0u; index < argument_count; ++index) {
        xb9_sysv_amd64_argument_plan plan;
        size_t aligned_cursor = 0u;
        (void)xb9_sysv_amd64_plan_argument(
            &argument_classifications[index], &state, &plan);
        out_argument_plans[index] = plan;
        if (!plan.is_stack) continue;
        (void)xb9_signature_align_up(stack_cursor, plan.stack_alignment,
                                     &aligned_cursor);
        out_stack_placements[stack_count].argument_index = index;
        out_stack_placements[stack_count].stack_offset = aligned_cursor;
        out_stack_placements[stack_count].stack_size = plan.stack_size;
        out_stack_placements[stack_count].stack_alignment = plan.stack_alignment;
        stack_cursor = aligned_cursor + plan.stack_size;
        ++stack_count;
    }

    *out_stack_placement_count = stack_count;
    *out_signature_plan = summary;
    return XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK;
}

const char *xb9_sysv_amd64_signature_planner_status_name(
    xb9_sysv_amd64_signature_planner_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK: return "ok";
    case XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_ARGUMENT:
        return "invalid-argument";
    case XB9_SYSV_AMD64_SIGNATURE_PLANNER_INVALID_CLASSIFICATION:
        return "invalid-classification";
    case XB9_SYSV_AMD64_SIGNATURE_PLANNER_BUFFER_TOO_SMALL:
        return "buffer-too-small";
    case XB9_SYSV_AMD64_SIGNATURE_PLANNER_SIZE_OVERFLOW:
        return "size-overflow";
    default: return "unknown";
    }
}
