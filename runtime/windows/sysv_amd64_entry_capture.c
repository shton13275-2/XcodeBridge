#include "sysv_amd64_entry_capture.h"

#include <stddef.h>
#include <string.h>

_Static_assert(offsetof(xb9_sysv_amd64_entry_context, incoming) == 0u,
               "entry snapshot must be the first context member");
_Static_assert(offsetof(xb9_sysv_amd64_entry_register_snapshot,
                        integer_registers) == 0u,
               "SysV GP snapshot offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_entry_register_snapshot,
                        sse_registers) == 48u,
               "SysV XMM snapshot offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_entry_register_snapshot,
                        incoming_stack_arguments) == 176u,
               "SysV stack snapshot offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_entry_context, win64_frame) == 4384u,
               "Win64 staging frame offset changed");
_Static_assert(offsetof(xb9_sysv_amd64_entry_context, result) == 6688u,
               "Win64 result snapshot offset changed");

static int xb9_entry_is_power_of_two(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static int xb9_entry_classification_is_valid(
    const xb9_sysv_amd64_classification *classification) {
    size_t expected_count, index;
    if (classification == NULL || classification->type_size == 0u ||
        classification->type_size > XB9_SYSV_AMD64_ENTRY_MAX_ARGUMENT_BYTES ||
        !xb9_entry_is_power_of_two(classification->type_alignment) ||
        classification->type_alignment >
            XB9_SYSV_AMD64_WIN64_INDIRECT_ALIGNMENT ||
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

static int xb9_entry_is_supported_return(
    const xb9_sysv_amd64_classification *classification,
    const xb9_sysv_amd64_signature_plan *signature,
    int *out_win64_hidden_result_pointer,
    int *out_sysv_hidden_result_pointer) {
    const xb9_sysv_amd64_return_plan *plan;
    size_t index;
    if (signature == NULL || out_win64_hidden_result_pointer == NULL ||
        out_sysv_hidden_result_pointer == NULL)
        return 0;
    *out_win64_hidden_result_pointer = 0;
    *out_sysv_hidden_result_pointer = 0;
    if (classification == NULL)
        return signature->result.has_value == 0u &&
               signature->result.has_hidden_result_pointer == 0u;
    if (!xb9_entry_classification_is_valid(classification))
        return 0;
    if (classification->type_size <= 8u) {
        /* Preserve the XB9-104 scalar API contract: scalar result metadata is
         * fully described by the supplied classification, even when an
         * older caller built its signature plan for arguments only. If a
         * result plan is present, reject a contradictory one. */
        if (classification->is_memory != 0u ||
            classification->eightbyte_count != 1u)
            return 0;
        if (signature->result.has_value != 0u &&
            (signature->result.is_memory != 0u ||
             signature->result.eightbyte_count != 1u ||
             signature->result.has_hidden_result_pointer != 0u))
            return 0;
        return classification->eightbytes[0] ==
                   XB9_SYSV_AMD64_CLASS_INTEGER ||
               classification->eightbytes[0] ==
                   XB9_SYSV_AMD64_CLASS_SSE;
    }
    if (classification->is_memory != 0u) {
        /* SysV MEMORY-class result: RDI carries the guest output pointer and
         * RAX must echo it. The Win64 target also uses hidden RCX sret, but
         * writes into this gateway-owned scratch buffer. */
        if (classification->type_size <= 16u ||
            signature->result.has_value == 0u ||
            signature->result.is_memory == 0u ||
            signature->result.has_hidden_result_pointer == 0u ||
            signature->result.hidden_result_pointer_return_register_is_rax == 0u ||
            signature->hidden_result_pointer_argument_register_index != 0u ||
            signature->result.eightbyte_count != classification->eightbyte_count)
            return 0;
        for (index = 0u; index < classification->eightbyte_count; ++index) {
            if (signature->result.locations[index].kind !=
                    XB9_SYSV_AMD64_RETURN_LOCATION_MEMORY ||
                signature->result.locations[index].eightbyte_class !=
                    XB9_SYSV_AMD64_CLASS_MEMORY)
                return 0;
        }
        *out_win64_hidden_result_pointer = 1;
        *out_sysv_hidden_result_pointer = 1;
        return 1;
    }

    if (signature->result.has_value == 0u ||
        signature->result.is_memory != 0u)
        return 0;

    /* A Windows x64 16-byte UDT uses an indirect hidden result buffer.
     * The generic gateway translates its bytes to either SysV RAX+RDX
     * (INTEGER+INTEGER) or XMM0+RAX (SSE+INTEGER). */
    if (classification->type_size != 16u ||
        classification->is_memory != 0u ||
        classification->eightbyte_count != 2u)
        return 0;

    plan = &signature->result;
    if (plan->eightbyte_count != 2u ||
        plan->has_hidden_result_pointer != 0u ||
        plan->locations[0].kind != XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER ||
        plan->locations[1].kind != XB9_SYSV_AMD64_RETURN_LOCATION_REGISTER)
        return 0;

    if (classification->eightbytes[0] == XB9_SYSV_AMD64_CLASS_INTEGER &&
        classification->eightbytes[1] == XB9_SYSV_AMD64_CLASS_INTEGER) {
        if (plan->locations[0].bank != XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
            plan->locations[0].register_index != 0u ||
            plan->locations[1].bank != XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
            plan->locations[1].register_index != 1u)
            return 0;
    } else if (classification->eightbytes[0] == XB9_SYSV_AMD64_CLASS_SSE &&
               classification->eightbytes[1] == XB9_SYSV_AMD64_CLASS_INTEGER) {
        if (plan->locations[0].bank != XB9_SYSV_AMD64_RETURN_BANK_SSE ||
            plan->locations[0].register_index != 0u ||
            plan->locations[1].bank != XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
            plan->locations[1].register_index != 0u)
            return 0;
    } else if (classification->eightbytes[0] == XB9_SYSV_AMD64_CLASS_SSE &&
               classification->eightbytes[1] == XB9_SYSV_AMD64_CLASS_SSE) {
        if (plan->locations[0].bank != XB9_SYSV_AMD64_RETURN_BANK_SSE ||
            plan->locations[0].register_index != 0u ||
            plan->locations[1].bank != XB9_SYSV_AMD64_RETURN_BANK_SSE ||
            plan->locations[1].register_index != 1u)
            return 0;
    } else if (classification->eightbytes[0] ==
                   XB9_SYSV_AMD64_CLASS_INTEGER &&
               classification->eightbytes[1] == XB9_SYSV_AMD64_CLASS_SSE) {
        if (plan->locations[0].bank != XB9_SYSV_AMD64_RETURN_BANK_INTEGER ||
            plan->locations[0].register_index != 0u ||
            plan->locations[1].bank != XB9_SYSV_AMD64_RETURN_BANK_SSE ||
            plan->locations[1].register_index != 0u)
            return 0;
    } else {
        return 0;
    }

    *out_win64_hidden_result_pointer = 1;
    return 1;
}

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
    size_t argument_count) {
    size_t index, expected_stack_count = 0u, previous_stack_end = 0u;
    int win64_hidden_result_pointer = 0;
    int sysv_hidden_result_pointer = 0;

    if (context == NULL || target == NULL || signature == NULL ||
        (argument_count != 0u &&
         (classifications == NULL || argument_plans == NULL ||
          value_kinds == NULL)) ||
        (stack_placement_count != 0u && stack_placements == NULL))
        return XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_ARGUMENT;

    if (argument_count > XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS ||
        signature->argument_count != argument_count ||
        stack_placement_count != signature->stack_area.stack_argument_count ||
        signature->argument_registers_used.integer_registers_used >
            XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS ||
        signature->argument_registers_used.sse_registers_used >
            XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS ||
        !xb9_entry_is_power_of_two(signature->stack_area.alignment) ||
        signature->stack_area.alignment < 16u)
        return XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_SIGNATURE;

    if (!xb9_entry_is_supported_return(
            return_classification, signature,
            &win64_hidden_result_pointer, &sysv_hidden_result_pointer))
        return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_RETURN;
    if (win64_hidden_result_pointer != 0 &&
        argument_count >= XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS)
        return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_RETURN;

    for (index = 0u; index < argument_count; ++index) {
        const xb9_sysv_amd64_classification *classification =
            &classifications[index];
        const xb9_sysv_amd64_argument_plan *plan = &argument_plans[index];
        size_t slot;

        if (!xb9_entry_classification_is_valid(classification) ||
            classification->eightbyte_count != plan->eightbyte_count ||
            plan->is_stack > 1u)
            return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
        if (value_kinds[index] < XB9_SYSV_AMD64_WIN64_VALUE_INTEGER ||
            value_kinds[index] > XB9_SYSV_AMD64_WIN64_VALUE_VECTOR)
            return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;

        if (plan->is_stack) {
            ++expected_stack_count;
            if (plan->stack_size < classification->type_size ||
                !xb9_entry_is_power_of_two(plan->stack_alignment) ||
                plan->stack_alignment < classification->type_alignment)
                return XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID;
            continue;
        }

        if (classification->is_memory)
            return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
        for (slot = 0u; slot < classification->eightbyte_count; ++slot) {
            const xb9_sysv_amd64_argument_location *location =
                &plan->locations[slot];
            xb9_sysv_amd64_eightbyte_class cls =
                classification->eightbytes[slot];
            if (cls == XB9_SYSV_AMD64_CLASS_NO_CLASS) {
                if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE)
                    return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
                continue;
            }
            if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER ||
                location->eightbyte_class != cls)
                return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
            if (cls == XB9_SYSV_AMD64_CLASS_INTEGER) {
                if (location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER ||
                    location->register_index >=
                        XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS ||
                    location->register_lane != 0u)
                    return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
            } else if (cls == XB9_SYSV_AMD64_CLASS_SSE ||
                       cls == XB9_SYSV_AMD64_CLASS_SSEUP) {
                if (location->bank != XB9_SYSV_AMD64_ARGUMENT_BANK_SSE ||
                    location->register_index >=
                        XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS ||
                    location->register_lane > 1u ||
                    location->register_width_bytes > 16u)
                    return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
            } else {
                return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
            }
        }
    }

    if (expected_stack_count != stack_placement_count)
        return XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID;

    for (index = 0u; index < stack_placement_count; ++index) {
        size_t prior, end;
        const xb9_sysv_amd64_stack_argument_placement *placement =
            &stack_placements[index];
        const xb9_sysv_amd64_argument_plan *plan;
        const xb9_sysv_amd64_classification *classification;

        if (placement->argument_index >= argument_count)
            return XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID;
        plan = &argument_plans[placement->argument_index];
        classification = &classifications[placement->argument_index];
        if (plan->is_stack == 0u ||
            placement->stack_size != plan->stack_size ||
            placement->stack_alignment != plan->stack_alignment ||
            placement->stack_alignment < classification->type_alignment ||
            !xb9_entry_is_power_of_two(placement->stack_alignment) ||
            (placement->stack_offset &
                (placement->stack_alignment - 1u)) != 0u ||
            placement->stack_offset < previous_stack_end ||
            placement->stack_offset > signature->stack_area.size ||
            placement->stack_size >
                signature->stack_area.size - placement->stack_offset)
            return XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID;
        end = placement->stack_offset + placement->stack_size;
        previous_stack_end = end;
        for (prior = 0u; prior < index; ++prior) {
            if (stack_placements[prior].argument_index ==
                placement->argument_index)
                return XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID;
        }
    }

    memset(context, 0, sizeof(*context));
    context->target = target;
    context->classifications = classifications;
    context->argument_plans = argument_plans;
    context->stack_placements = stack_placements;
    context->stack_placement_count = stack_placement_count;
    context->signature = signature;
    context->return_classification = return_classification;
    context->value_kinds = value_kinds;
    context->argument_count = argument_count;
    context->win64_uses_hidden_result_pointer =
        (uint8_t)win64_hidden_result_pointer;
    context->sysv_uses_hidden_result_pointer =
        (uint8_t)sysv_hidden_result_pointer;
    context->status = XB9_SYSV_AMD64_ENTRY_CAPTURE_OK;
    return XB9_SYSV_AMD64_ENTRY_CAPTURE_OK;
}

static const xb9_sysv_amd64_stack_argument_placement *
xb9_entry_find_stack_placement(const xb9_sysv_amd64_entry_context *context,
                               size_t argument_index) {
    size_t index;
    for (index = 0u; index < context->stack_placement_count; ++index) {
        if (context->stack_placements[index].argument_index == argument_index)
            return &context->stack_placements[index];
    }
    return NULL;
}

static xb9_sysv_amd64_entry_capture_status xb9_entry_capture_one_argument(
    xb9_sysv_amd64_entry_context *context,
    size_t argument_index,
    xb9_sysv_amd64_win64_argument_value *out_value) {
    const xb9_sysv_amd64_classification *classification =
        &context->classifications[argument_index];
    const xb9_sysv_amd64_argument_plan *plan =
        &context->argument_plans[argument_index];
    unsigned char *destination = context->argument_bytes[argument_index];
    size_t index;

    memset(destination, 0, XB9_SYSV_AMD64_ENTRY_MAX_ARGUMENT_BYTES);

    if (plan->is_stack) {
        const xb9_sysv_amd64_stack_argument_placement *placement =
            xb9_entry_find_stack_placement(context, argument_index);
        if (placement == NULL || context->incoming.incoming_stack_arguments == NULL ||
            placement->stack_offset > context->signature->stack_area.size ||
            classification->type_size >
                context->signature->stack_area.size - placement->stack_offset)
            return XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID;
        memcpy(destination,
               context->incoming.incoming_stack_arguments +
                   placement->stack_offset,
               classification->type_size);
    } else {
        for (index = 0u; index < classification->eightbyte_count; ++index) {
            const xb9_sysv_amd64_argument_location *location =
                &plan->locations[index];
            xb9_sysv_amd64_eightbyte_class cls =
                classification->eightbytes[index];
            size_t copy_size = classification->type_size - index * 8u;
            const unsigned char *source;
            if (copy_size > 8u) copy_size = 8u;
            if (cls == XB9_SYSV_AMD64_CLASS_NO_CLASS) {
                if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_NONE)
                    return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
                continue;
            }
            if (location->kind != XB9_SYSV_AMD64_ARGUMENT_LOCATION_REGISTER ||
                location->eightbyte_class != cls)
                return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;

            if (location->bank == XB9_SYSV_AMD64_ARGUMENT_BANK_INTEGER) {
                if (location->register_index >=
                    XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS ||
                    location->register_lane != 0u)
                    return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
                source = (const unsigned char *)&context->incoming.integer_registers[
                    location->register_index];
            } else if (location->bank == XB9_SYSV_AMD64_ARGUMENT_BANK_SSE) {
                size_t lane_offset = (size_t)location->register_lane * 8u;
                if (location->register_index >=
                        XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS ||
                    lane_offset > 8u ||
                    location->register_width_bytes > 16u)
                    return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
                source = context->incoming.sse_registers[
                    location->register_index] + lane_offset;
            } else {
                return XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT;
            }
            memcpy(destination + index * 8u, source, copy_size);
        }
    }

    out_value->bytes = destination;
    out_value->byte_count = classification->type_size;
    out_value->alignment = classification->type_alignment;
    out_value->kind = context->value_kinds[argument_index];
    return XB9_SYSV_AMD64_ENTRY_CAPTURE_OK;
}

/* Called by the assembly entry after all incoming SysV registers are saved. */
void xb9_sysv_amd64_capture_and_invoke(xb9_sysv_amd64_entry_context *context) {
    xb9_sysv_amd64_win64_argument_value values
        [XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS];
    size_t index;
    xb9_sysv_amd64_win64_invoke_status invoke_status;

    if (context == NULL) return;
    memset(&context->result, 0, sizeof(context->result));
    context->status = XB9_SYSV_AMD64_ENTRY_CAPTURE_OK;

    for (index = 0u; index < context->argument_count; ++index) {
        context->status = xb9_entry_capture_one_argument(
            context, index, &values[index]);
        if (context->status != XB9_SYSV_AMD64_ENTRY_CAPTURE_OK) return;
    }

    if (xb9_sysv_amd64_build_win64_call_frame_with_hidden_result(
            context->argument_plans, context->classifications,
            context->signature, values, context->argument_count,
            context->win64_uses_hidden_result_pointer != 0u
                ? context->win64_return_storage : NULL,
            &context->win64_frame) !=
        XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK) {
        context->status =
            XB9_SYSV_AMD64_ENTRY_CAPTURE_MATERIALIZATION_FAILED;
        return;
    }

    invoke_status = xb9_sysv_amd64_win64_invoke_frame(
        context->target, &context->win64_frame, &context->result);
    if (invoke_status != XB9_SYSV_AMD64_WIN64_INVOKE_OK) {
        context->status = XB9_SYSV_AMD64_ENTRY_CAPTURE_DISPATCH_FAILED;
        return;
    }

    if (context->sysv_uses_hidden_result_pointer != 0u) {
        uintptr_t guest_result_pointer =
            context->incoming.integer_registers[
                context->signature->hidden_result_pointer_argument_register_index];
        if (guest_result_pointer == 0u) {
            context->status = XB9_SYSV_AMD64_ENTRY_CAPTURE_DISPATCH_FAILED;
            return;
        }
        memcpy((void *)guest_result_pointer, context->win64_return_storage,
               context->return_classification->type_size);
        context->result.integer_rax = guest_result_pointer;
        memset(context->result.sse_xmm0, 0,
               sizeof(context->result.sse_xmm0));
    } else if (context->win64_uses_hidden_result_pointer != 0u) {
        if (context->return_classification->eightbytes[0] ==
                XB9_SYSV_AMD64_CLASS_INTEGER &&
            context->return_classification->eightbytes[1] ==
                XB9_SYSV_AMD64_CLASS_INTEGER) {
            memcpy(&context->result.integer_rax,
                   context->win64_return_storage, 8u);
            memcpy(&context->result.integer_rdx,
                   context->win64_return_storage + 8u, 8u);
        } else if (context->return_classification->eightbytes[0] ==
                       XB9_SYSV_AMD64_CLASS_SSE &&
                   context->return_classification->eightbytes[1] ==
                       XB9_SYSV_AMD64_CLASS_SSE) {
            memcpy(context->result.sse_xmm0,
                   context->win64_return_storage, 8u);
            memcpy(context->result.sse_xmm1,
                   context->win64_return_storage + 8u, 8u);
        } else if (context->return_classification->eightbytes[0] ==
                       XB9_SYSV_AMD64_CLASS_INTEGER &&
                   context->return_classification->eightbytes[1] ==
                       XB9_SYSV_AMD64_CLASS_SSE) {
            memcpy(&context->result.integer_rax,
                   context->win64_return_storage, 8u);
            memcpy(context->result.sse_xmm0,
                   context->win64_return_storage + 8u, 8u);
        } else {
            memcpy(context->result.sse_xmm0,
                   context->win64_return_storage, 8u);
            memcpy(&context->result.integer_rax,
                   context->win64_return_storage + 8u, 8u);
        }
    }
}

typedef struct xb9_sysv_amd64_entry_tls_pool {
    size_t depth;
    xb9_sysv_amd64_entry_context contexts
        [XB9_SYSV_AMD64_ENTRY_TLS_NESTING_LIMIT];
} xb9_sysv_amd64_entry_tls_pool;

#if defined(_MSC_VER) && !defined(__clang__)
#define XB9_ENTRY_THREAD_LOCAL __declspec(thread)
#else
#define XB9_ENTRY_THREAD_LOCAL _Thread_local
#endif

static XB9_ENTRY_THREAD_LOCAL xb9_sysv_amd64_entry_tls_pool
    xb9_entry_tls_context_pool;

xb9_sysv_amd64_entry_capture_status xb9_sysv_amd64_entry_binding_validate(
    const xb9_sysv_amd64_entry_binding *binding) {
    xb9_sysv_amd64_entry_context validation_context;
    if (binding == NULL)
        return XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_ARGUMENT;
    return xb9_sysv_amd64_entry_context_initialize(
        &validation_context, binding->target, binding->classifications,
        binding->argument_plans, binding->stack_placements,
        binding->stack_placement_count, binding->signature,
        binding->return_classification, binding->value_kinds,
        binding->argument_count);
}

void xb9_sysv_amd64_tls_capture_and_invoke(
    const xb9_sysv_amd64_entry_binding *binding,
    const xb9_sysv_amd64_entry_register_snapshot *incoming,
    xb9_sysv_amd64_win64_return_snapshot *out_result) {
    xb9_sysv_amd64_entry_context *context;
    xb9_sysv_amd64_entry_capture_status status;

    if (out_result == NULL) return;
    memset(out_result, 0, sizeof(*out_result));
    if (binding == NULL || incoming == NULL) return;

    /* A separate slot per active call supports same-thread callback recursion
     * and simultaneous calls from unrelated OS threads. */
    if (xb9_entry_tls_context_pool.depth >=
        XB9_SYSV_AMD64_ENTRY_TLS_NESTING_LIMIT)
        return;

    context = &xb9_entry_tls_context_pool.contexts[
        xb9_entry_tls_context_pool.depth++];
    status = xb9_sysv_amd64_entry_context_initialize(
        context, binding->target, binding->classifications,
        binding->argument_plans, binding->stack_placements,
        binding->stack_placement_count, binding->signature,
        binding->return_classification, binding->value_kinds,
        binding->argument_count);
    if (status == XB9_SYSV_AMD64_ENTRY_CAPTURE_OK) {
        context->incoming = *incoming;
        xb9_sysv_amd64_capture_and_invoke(context);
        *out_result = context->result;
    }
    --xb9_entry_tls_context_pool.depth;
}

#undef XB9_ENTRY_THREAD_LOCAL

const char *xb9_sysv_amd64_entry_capture_status_name(
    xb9_sysv_amd64_entry_capture_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_OK: return "ok";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_ARGUMENT:
        return "invalid-argument";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_SIGNATURE:
        return "invalid-signature";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_RETURN:
        return "unsupported-return";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_UNSUPPORTED_ARGUMENT:
        return "unsupported-argument";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_STACK_LAYOUT_INVALID:
        return "stack-layout-invalid";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_MATERIALIZATION_FAILED:
        return "materialization-failed";
    case XB9_SYSV_AMD64_ENTRY_CAPTURE_DISPATCH_FAILED:
        return "dispatch-failed";
    default: return "unknown";
    }
}
