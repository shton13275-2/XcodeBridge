#include "sysv_amd64_win64_call_frame.h"

#include <string.h>

static int xb9_win64_is_power_of_two(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static int xb9_win64_align_up(size_t value, size_t alignment, size_t *out) {
    size_t mask;
    if (out == NULL || !xb9_win64_is_power_of_two(alignment)) return 0;
    mask = alignment - 1u;
    if (value > SIZE_MAX - mask) return 0;
    *out = (value + mask) & ~mask;
    return 1;
}

static size_t xb9_win64_expected_eightbytes(size_t byte_count) {
    size_t count = 1u + ((byte_count - 1u) / 8u);
    return count > XB9_SYSV_AMD64_MAX_EIGHTBYTES
        ? XB9_SYSV_AMD64_MAX_EIGHTBYTES : count;
}

static int xb9_win64_is_small_aggregate(size_t byte_count) {
    return byte_count == 1u || byte_count == 2u ||
           byte_count == 4u || byte_count == 8u;
}

static int xb9_win64_is_indirect(
    const xb9_sysv_amd64_win64_argument_value *argument) {
    if (argument->kind == XB9_SYSV_AMD64_WIN64_VALUE_VECTOR) return 1;
    return argument->kind == XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE &&
           !xb9_win64_is_small_aggregate(argument->byte_count);
}

static xb9_sysv_amd64_win64_call_frame_status xb9_win64_validate_value(
    const xb9_sysv_amd64_argument_plan *plan,
    const xb9_sysv_amd64_classification *classification,
    const xb9_sysv_amd64_win64_argument_value *argument) {
    if (argument->bytes == NULL || argument->byte_count == 0u ||
        !xb9_win64_is_power_of_two(argument->alignment) ||
        argument->alignment > XB9_SYSV_AMD64_WIN64_INDIRECT_ALIGNMENT ||
        classification->type_size != argument->byte_count ||
        classification->type_alignment != argument->alignment ||
        classification->is_memory > 1u ||
        classification->eightbyte_count != plan->eightbyte_count)
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE;

    if (plan->eightbyte_count !=
        xb9_win64_expected_eightbytes(argument->byte_count))
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE;

    switch (argument->kind) {
    case XB9_SYSV_AMD64_WIN64_VALUE_INTEGER:
        if (argument->byte_count > sizeof(uintptr_t))
            return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE;
        break;
    case XB9_SYSV_AMD64_WIN64_VALUE_FLOAT32:
        if (argument->byte_count != sizeof(float))
            return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE;
        break;
    case XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64:
        if (argument->byte_count != sizeof(double))
            return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE;
        break;
    case XB9_SYSV_AMD64_WIN64_VALUE_AGGREGATE:
    case XB9_SYSV_AMD64_WIN64_VALUE_VECTOR:
        break;
    default:
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE;
    }
    return XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK;
}

xb9_sysv_amd64_win64_call_frame_status
xb9_sysv_amd64_build_win64_call_frame_with_hidden_result(
    const xb9_sysv_amd64_argument_plan *sysv_argument_plans,
    const xb9_sysv_amd64_classification *sysv_argument_classifications,
    const xb9_sysv_amd64_signature_plan *sysv_signature,
    const xb9_sysv_amd64_win64_argument_value *arguments,
    size_t argument_count,
    void *hidden_result_buffer,
    xb9_sysv_amd64_win64_call_frame *out_frame) {
    size_t index, source_stack_count = 0u, indirect_cursor = 0u;
    size_t positional_shift = hidden_result_buffer != NULL ? 1u : 0u;
    size_t outgoing_argument_count;
    size_t indirect_offsets[XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS] = {0u};
    size_t final_stack_bytes;
    uint8_t indirect_arguments[XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS] = {0u};
    xb9_sysv_amd64_win64_call_frame_status status;

    if (sysv_signature == NULL || out_frame == NULL ||
        (argument_count != 0u &&
         (sysv_argument_plans == NULL ||
          sysv_argument_classifications == NULL || arguments == NULL)))
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_ARGUMENT;
    if (sizeof(uintptr_t) != sizeof(uint64_t))
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_UNSUPPORTED_POINTER_WIDTH;
    if (argument_count > XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS ||
        sysv_signature->argument_count != argument_count ||
        sysv_signature->argument_registers_used.integer_registers_used >
            XB9_SYSV_AMD64_INTEGER_ARGUMENT_REGISTERS ||
        sysv_signature->argument_registers_used.sse_registers_used >
            XB9_SYSV_AMD64_SSE_ARGUMENT_REGISTERS)
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_SIGNATURE_PLAN;

    if (argument_count > SIZE_MAX - positional_shift)
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_SIZE_OVERFLOW;
    outgoing_argument_count = argument_count + positional_shift;
    if (outgoing_argument_count > XB9_SYSV_AMD64_WIN64_MAX_ARGUMENTS)
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_STORAGE_EXHAUSTED;

    /* Preflight every source plan, value, and indirect temporary offset.
     * No caller-owned output is touched until all validation succeeds. */
    for (index = 0u; index < argument_count; ++index) {
        size_t expected_count, aligned_offset;
        const xb9_sysv_amd64_argument_plan *plan = &sysv_argument_plans[index];
        const xb9_sysv_amd64_win64_argument_value *argument = &arguments[index];

        status = xb9_win64_validate_value(
            plan, &sysv_argument_classifications[index], argument);
        if (status != XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK) return status;

        expected_count = xb9_win64_expected_eightbytes(argument->byte_count);
        if (plan->is_stack > 1u || plan->eightbyte_count != expected_count)
            return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_SIGNATURE_PLAN;
        if (plan->is_stack) {
            if (plan->stack_size == 0u ||
                !xb9_win64_is_power_of_two(plan->stack_alignment))
                return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_SIGNATURE_PLAN;
            ++source_stack_count;
        }

        if (xb9_win64_is_indirect(argument)) {
            if (!xb9_win64_align_up(indirect_cursor, argument->alignment,
                                    &aligned_offset))
                return XB9_SYSV_AMD64_WIN64_CALL_FRAME_SIZE_OVERFLOW;
            if (aligned_offset > XB9_SYSV_AMD64_WIN64_MAX_INDIRECT_BYTES ||
                argument->byte_count >
                    XB9_SYSV_AMD64_WIN64_MAX_INDIRECT_BYTES - aligned_offset)
                return XB9_SYSV_AMD64_WIN64_CALL_FRAME_STORAGE_EXHAUSTED;
            indirect_offsets[index] = aligned_offset;
            indirect_arguments[index] = 1u;
            indirect_cursor = aligned_offset + argument->byte_count;
        }
    }

    if (source_stack_count != sysv_signature->stack_area.stack_argument_count)
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_SIGNATURE_PLAN;

    final_stack_bytes = outgoing_argument_count >
            XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS
        ? (outgoing_argument_count -
           XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS) * 8u
        : 0u;
    if (final_stack_bytes > XB9_SYSV_AMD64_WIN64_MAX_STACK_ARGUMENT_BYTES)
        return XB9_SYSV_AMD64_WIN64_CALL_FRAME_STORAGE_EXHAUSTED;

    memset(out_frame, 0, sizeof(*out_frame));
    out_frame->argument_count = outgoing_argument_count;
    out_frame->stack_argument_bytes = final_stack_bytes;
    out_frame->indirect_storage_bytes = indirect_cursor;

    if (positional_shift != 0u) {
        out_frame->integer_registers[0] =
            (uintptr_t)hidden_result_buffer;
        out_frame->argument_transport[0] =
            XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT;
        out_frame->source_argument_was_stack[0] = 0u;
    }

    for (index = 0u; index < argument_count; ++index) {
        const xb9_sysv_amd64_win64_argument_value *argument = &arguments[index];
        const int indirect = indirect_arguments[index] != 0u;
        const size_t outgoing_index = index + positional_shift;
        const size_t stack_offset =
            outgoing_index >= XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS
                ? (outgoing_index -
                   XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS) * 8u
                : 0u;
        uintptr_t indirect_pointer = 0u;
        const void *source_bytes = argument->bytes;
        size_t copy_size = argument->byte_count;

        out_frame->source_argument_was_stack[outgoing_index] =
            sysv_argument_plans[index].is_stack;
        if (indirect) {
            unsigned char *temporary =
                out_frame->indirect_storage + indirect_offsets[index];
            memcpy(temporary, argument->bytes, argument->byte_count);
            indirect_pointer = (uintptr_t)(void *)temporary;
            source_bytes = &indirect_pointer;
            copy_size = sizeof(indirect_pointer);
        }

        if (outgoing_index < XB9_SYSV_AMD64_WIN64_POSITIONAL_REGISTERS) {
            if (!indirect &&
                (argument->kind == XB9_SYSV_AMD64_WIN64_VALUE_FLOAT32 ||
                 argument->kind == XB9_SYSV_AMD64_WIN64_VALUE_FLOAT64)) {
                memcpy(out_frame->sse_registers[outgoing_index],
                       source_bytes, copy_size);
                out_frame->argument_transport[outgoing_index] =
                    XB9_SYSV_AMD64_WIN64_TRANSPORT_SSE_REGISTER;
            } else {
                memcpy(&out_frame->integer_registers[outgoing_index],
                       source_bytes, copy_size);
                out_frame->argument_transport[outgoing_index] = indirect
                    ? XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER_INDIRECT
                    : XB9_SYSV_AMD64_WIN64_TRANSPORT_INTEGER_REGISTER;
            }
        } else {
            memcpy(out_frame->stack_arguments + stack_offset,
                   source_bytes, copy_size);
            out_frame->argument_transport[outgoing_index] = indirect
                ? XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_INDIRECT
                : XB9_SYSV_AMD64_WIN64_TRANSPORT_STACK_VALUE;
        }
    }

    return XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK;
}


xb9_sysv_amd64_win64_call_frame_status
xb9_sysv_amd64_build_win64_call_frame(
    const xb9_sysv_amd64_argument_plan *sysv_argument_plans,
    const xb9_sysv_amd64_classification *sysv_argument_classifications,
    const xb9_sysv_amd64_signature_plan *sysv_signature,
    const xb9_sysv_amd64_win64_argument_value *arguments,
    size_t argument_count,
    xb9_sysv_amd64_win64_call_frame *out_frame) {
    return xb9_sysv_amd64_build_win64_call_frame_with_hidden_result(
        sysv_argument_plans, sysv_argument_classifications, sysv_signature,
        arguments, argument_count, NULL, out_frame);
}

const char *xb9_sysv_amd64_win64_call_frame_status_name(
    xb9_sysv_amd64_win64_call_frame_status status) {
    switch (status) {
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_OK: return "ok";
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_ARGUMENT:
        return "invalid-argument";
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_SIGNATURE_PLAN:
        return "invalid-signature-plan";
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_INVALID_VALUE:
        return "invalid-value";
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_STORAGE_EXHAUSTED:
        return "storage-exhausted";
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_SIZE_OVERFLOW:
        return "size-overflow";
    case XB9_SYSV_AMD64_WIN64_CALL_FRAME_UNSUPPORTED_POINTER_WIDTH:
        return "unsupported-pointer-width";
    default:
        return "unknown";
    }
}
