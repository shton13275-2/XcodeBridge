#include "sysv_amd64_argument_planner.h"

#include <stdint.h>
#include <string.h>

static int xb9_is_power_of_two_size(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static int xb9_align_up_size(size_t value, size_t alignment, size_t *out) {
    size_t mask;
    if (out == NULL || !xb9_is_power_of_two_size(alignment)) return 0;
    mask = alignment - 1u;
    if (value > SIZE_MAX - mask) return 0;
    *out = (value + mask) & ~mask;
    return 1;
}

static xb9_sysv_amd64_argument_planner_status
xb9_validate_classification(
    const xb9_sysv_amd64_classification *classification) {
    size_t expected_count, index;
    if (classification == NULL || classification->type_size == 0u ||
        !xb9_is_power_of_two_size(classification->type_alignment) ||
        classification->is_memory > 1u)
        return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;

    expected_count = 1u + ((classification->type_size - 1u) / 8u);
    if (expected_count > XB9_SYSV_AMD64_MAX_EIGHTBYTES)
        expected_count = XB9_SYSV_AMD64_MAX_EIGHTBYTES;
    if (classification->eightbyte_count != expected_count)
        return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;

    for (index = 0u; index < expected_count; ++index) {
        xb9_sysv_amd64_eightbyte_class cls =
            classification->eightbytes[index];
        if (classification->is_memory) {
            if (cls != XB9_SYSV_AMD64_CLASS_MEMORY)
                return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;
            continue;
        }
        if (cls == XB9_SYSV_AMD64_CLASS_MEMORY ||
            cls < XB9_SYSV_AMD64_CLASS_NO_CLASS ||
            cls > XB9_SYSV_AMD64_CLASS_SSEUP)
            return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;
        if (cls == XB9_SYSV_AMD64_CLASS_SSEUP) {
            xb9_sysv_amd64_eightbyte_class previous;
            if (index == 0u)
                return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;
            previous = classification->eightbytes[index - 1u];
            if (previous != XB9_SYSV_AMD64_CLASS_SSE &&
                previous != XB9_SYSV_AMD64_CLASS_SSEUP)
                return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;
        }
    }
    return XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK;
}

static void xb9_set_stack_plan(
    const xb9_sysv_amd64_classification *classification,
    xb9_sysv_amd64_argument_plan *plan) {
    size_t index;
    size_t alignment = classification->type_alignment;
    if (alignment < 8u) alignment = 8u;

    plan->is_stack = 1u;
    plan->stack_alignment = alignment;
    (void)xb9_align_up_size(classification->type_size, 8u,
                            &plan->stack_size);
    for (index = 0u; index < classification->eightbyte_count; ++index) {
        xb9_sysv_amd64_argument_location *location = &plan->locations[index];
        location->eightbyte_class = classification->eightbytes[index];
        location->kind =
            classification->eightbytes[index] == XB9_SYSV_AMD64_CLASS_NO_CLASS
                ? XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE
                : XB9_SYSV_AMD64_ARGUMENT_LOCATION_STACK;
        location->bank = XB9_SYSV_AMD64_ARGUMENT_BANK_NONE;
    }
}

xb9_sysv_amd64_argument_planner_status xb9_sysv_amd64_plan_argument(
    const xb9_sysv_amd64_classification *classification,
    xb9_sysv_amd64_argument_state *inout_state,
    xb9_sysv_amd64_argument_plan *out_plan) {
    xb9_sysv_amd64_argument_planner_status validation;
    xb9_sysv_amd64_argument_state next_state;
    xb9_sysv_amd64_argument_plan plan;
    size_t index, needed_integer = 0u, needed_sse = 0u;
    size_t active_sse_first = 0u;
    uint8_t active_sse_register = 0u, active_sse_lane = 0u;
    int have_active_sse = 0;

    if (classification == NULL || inout_state == NULL || out_plan == NULL)
        return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_ARGUMENT;

    validation = xb9_validate_classification(classification);
    if (validation != XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK) return validation;
    if (inout_state->integer_registers_used >
            XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS ||
        inout_state->sse_registers_used >
            XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS)
        return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_ARGUMENT;

    memset(&plan, 0, sizeof(plan));
    plan.eightbyte_count = classification->eightbyte_count;

    if (classification->is_memory) {
        if (!xb9_align_up_size(classification->type_size, 8u,
                               &plan.stack_size))
            return XB9_SYSV_AMD64_ARGUMENT_PLANNER_SIZE_OVERFLOW;
        xb9_set_stack_plan(classification, &plan);
        *out_plan = plan;
        return XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK;
    }

    for (index = 0u; index < classification->eightbyte_count; ++index) {
        switch (classification->eightbytes[index]) {
        case XB9_SYSV_AMD64_CLASS_INTEGER:
            ++needed_integer;
            break;
        case XB9_SYSV_AMD64_CLASS_SSE:
            ++needed_sse;
            break;
        case XB9_SYSV_AMD64_CLASS_SSEUP:
        case XB9_SYSV_AMD64_CLASS_NO_CLASS:
            break;
        case XB9_SYSV_AMD64_CLASS_MEMORY:
        default:
            return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;
        }
    }

    /* The register allocation is atomic for each aggregate argument. */
    if (needed_integer >
            XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS -
                inout_state->integer_registers_used ||
        needed_sse >
            XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS -
                inout_state->sse_registers_used) {
        if (!xb9_align_up_size(classification->type_size, 8u,
                               &plan.stack_size))
            return XB9_SYSV_AMD64_ARGUMENT_PLANNER_SIZE_OVERFLOW;
        xb9_set_stack_plan(classification, &plan);
        *out_plan = plan;
        return XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK;
    }

    next_state = *inout_state;
    for (index = 0u; index < classification->eightbyte_count; ++index) {
        xb9_sysv_amd64_argument_location *location = &plan.locations[index];
        xb9_sysv_amd64_eightbyte_class cls =
            classification->eightbytes[index];

        location->eightbyte_class = cls;
        if (cls == XB9_SYSV_AMD64_CLASS_NO_CLASS) {
            location->kind = XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE;
            continue;
        }
        location->kind = XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER;

        if (cls == XB9_SYSV_AMD64_CLASS_INTEGER) {
            location->bank = XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER;
            location->register_index = next_state.integer_registers_used;
            next_state.integer_registers_used++;
            have_active_sse = 0;
            continue;
        }

        if (cls == XB9_SYSV_AMD64_CLASS_SSE) {
            location->bank = XB9_SYSV_AMD64_ARGUMENT_BANK_SSE;
            location->register_index = next_state.sse_registers_used;
            location->register_lane = 0u;
            location->register_width_bytes = 16u;
            active_sse_first = index;
            active_sse_register = next_state.sse_registers_used;
            active_sse_lane = 0u;
            have_active_sse = 1;
            next_state.sse_registers_used++;
            continue;
        }

        /* Validation guarantees SSEUP extends the immediately preceding
         * vector-register chain and therefore consumes no additional XMM. */
        if (!have_active_sse || active_sse_lane >= 3u)
            return XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION;
        active_sse_lane++;
        location->bank = XB9_SYSV_AMD64_ARGUMENT_BANK_SSE;
        location->register_index = active_sse_register;
        location->register_lane = active_sse_lane;
        location->register_width_bytes =
            active_sse_lane >= 2u ? 32u : 16u;
        for (size_t prior = active_sse_first; prior <= index; ++prior) {
            plan.locations[prior].register_width_bytes =
                location->register_width_bytes;
        }
    }

    *inout_state = next_state;
    *out_plan = plan;
    return XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK;
}

const char *xb9_sysv_amd64_argument_planner_status_name(
    xb9_sysv_amd64_argument_planner_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_ARGUMENT_PLANNER_OK: return "ok";
    case XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_ARGUMENT:
        return "invalid-argument";
    case XB9_SYSV_AMD64_ARGUMENT_PLANNER_INVALID_CLASSIFICATION:
        return "invalid-classification";
    case XB9_SYSV_AMD64_ARGUMENT_PLANNER_SIZE_OVERFLOW:
        return "size-overflow";
    default: return "unknown";
    }
}
