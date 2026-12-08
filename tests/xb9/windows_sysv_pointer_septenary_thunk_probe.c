#include "long_double_thunk_manager.h"

#include <stdint.h>
#include <stdio.h>
#include <windows.h>

/* Satisfies the XB9-82 fixed-target symbol in the shared assembly object. */
double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

static volatile unsigned callback_a_calls = 0u;
static volatile unsigned callback_b_calls = 0u;

typedef uintptr_t (XB9_SYSV_ABI *xb9_sysv_pointer_septenary_entry)(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh);

static uintptr_t xb9_septenary_mix(
    uintptr_t seed,
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh) {
    return seed ^
        ((first * (uintptr_t)3u) ^ (second * (uintptr_t)5u)) ^
        ((third * (uintptr_t)7u) ^ (fourth * (uintptr_t)11u)) ^
        ((fifth * (uintptr_t)13u) ^ (sixth * (uintptr_t)17u)) ^
        ((seventh * (uintptr_t)19u) + (uintptr_t)0x5A5Au);
}

uintptr_t XB9_WIN64_ABI xb9_pointer_septenary_callback_a(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh) {
    ++callback_a_calls;
    return xb9_septenary_mix((uintptr_t)0x11223344u, first, second, third,
                              fourth, fifth, sixth, seventh);
}

uintptr_t XB9_WIN64_ABI xb9_pointer_septenary_callback_b(
    uintptr_t first, uintptr_t second, uintptr_t third, uintptr_t fourth,
    uintptr_t fifth, uintptr_t sixth, uintptr_t seventh) {
    ++callback_b_calls;
    return xb9_septenary_mix((uintptr_t)0x55667788u, first, second, third,
                              fourth, fifth, sixth, seventh);
}

static int test_validation(void) {
    xb9_sysv_pointer_septenary_thunk thunk = {0};
    if (xb9_sysv_pointer_septenary_thunk_create(NULL, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    if (thunk.entry_point != NULL || thunk.allocation_base != NULL ||
        thunk.allocation_size != 0u)
        return 0;
    if (xb9_sysv_pointer_septenary_thunk_create(
            xb9_pointer_septenary_callback_a, NULL) !=
        XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT)
        return 0;
    return xb9_sysv_pointer_septenary_thunk_destroy(&thunk) ==
           XB9_LONG_DOUBLE_THUNK_OK;
}

static int test_stack_argument_translation(void) {
    xb9_sysv_pointer_septenary_thunk thunk_a = {0};
    xb9_sysv_pointer_septenary_thunk thunk_b = {0};
    xb9_sysv_pointer_septenary_entry entry_a;
    xb9_sysv_pointer_septenary_entry entry_b;
    MEMORY_BASIC_INFORMATION info;
    const uintptr_t first = (uintptr_t)UINT64_C(0x0123456789ABCDEF);
    const uintptr_t second = (uintptr_t)UINT64_C(0xFEDCBA9876543210);
    const uintptr_t third = (uintptr_t)UINT64_C(0x0F1E2D3C4B5A6978);
    const uintptr_t fourth = (uintptr_t)UINT64_C(0x78695A4B3C2D1E0F);
    const uintptr_t fifth = (uintptr_t)UINT64_C(0x13579BDF2468ACE0);
    const uintptr_t sixth = (uintptr_t)UINT64_C(0x02468ACE13579BDF);
    const uintptr_t seventh = (uintptr_t)UINT64_C(0xA5A55A5AF0F00F0F);
    uintptr_t result_a, result_b;
    int ok = 0;

    if (xb9_sysv_pointer_septenary_thunk_create(
            xb9_pointer_septenary_callback_a, &thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (xb9_sysv_pointer_septenary_thunk_create(
            xb9_pointer_septenary_callback_b, &thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    if (thunk_a.entry_point == NULL || thunk_b.entry_point == NULL ||
        thunk_a.entry_point == thunk_b.entry_point)
        goto cleanup;

    if (VirtualQuery(thunk_a.entry_point, &info, sizeof(info)) == 0u ||
        info.State != MEM_COMMIT || info.Protect != PAGE_EXECUTE_READ)
        goto cleanup;
    if (VirtualQuery(thunk_b.entry_point, &info, sizeof(info)) == 0u ||
        info.State != MEM_COMMIT || info.Protect != PAGE_EXECUTE_READ)
        goto cleanup;

    entry_a = (xb9_sysv_pointer_septenary_entry)thunk_a.entry_point;
    entry_b = (xb9_sysv_pointer_septenary_entry)thunk_b.entry_point;
    callback_a_calls = 0u;
    callback_b_calls = 0u;

    /* Clang emits the SysV six-register + seventh-stack-argument call here. */
    result_a = entry_a(first, second, third, fourth, fifth, sixth, seventh);
    if (result_a != xb9_septenary_mix(
            (uintptr_t)0x11223344u, first, second, third, fourth,
            fifth, sixth, seventh) ||
        callback_a_calls != 1u || callback_b_calls != 0u)
        goto cleanup;

    result_b = entry_b(first, second, third, fourth, fifth, sixth, seventh);
    if (result_b != xb9_septenary_mix(
            (uintptr_t)0x55667788u, first, second, third, fourth,
            fifth, sixth, seventh) ||
        callback_a_calls != 1u || callback_b_calls != 1u)
        goto cleanup;

    ok = 1;
cleanup:
    if (xb9_sysv_pointer_septenary_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (xb9_sysv_pointer_septenary_thunk_destroy(&thunk_b) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    if (thunk_a.entry_point != NULL || thunk_a.allocation_base != NULL ||
        thunk_b.entry_point != NULL || thunk_b.allocation_base != NULL ||
        thunk_a.allocation_size != 0u || thunk_b.allocation_size != 0u)
        ok = 0;
    if (xb9_sysv_pointer_septenary_thunk_destroy(&thunk_a) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    return ok;
}

int main(void) {
    if (!test_validation()) return 1;
    if (!test_stack_argument_translation()) return 2;
    puts("XB9_92_SYSV_POINTER_SEPTENARY_THUNK_OK");
    puts("XB9_92_SYSV_SEVENTH_STACK_ARGUMENT_TO_WIN64_STACK_OK");
    puts("XB9_92_PER_SYMBOL_SEPTENARY_DISPATCH_OK");
    return 0;
}
