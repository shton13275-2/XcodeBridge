#include "long_double_thunk_manager.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

typedef uintptr_t (XB9_SYSV_ABI *xb9_guest_unary_entry)(uintptr_t value);

enum { XB9_TEST_THREAD_COUNT = 8, XB9_TEST_THREAD_ITERATIONS = 512 };

typedef struct xb9_thread_probe {
    xb9_guest_unary_entry entry;
    HANDLE start_event;
    uintptr_t base;
} xb9_thread_probe;

static xb9_guest_unary_entry g_recursive_entry;

/* The shared legacy assembly object also exports its fixed ext80 test thunk. */
double XB9_WIN64_ABI xb9_windows_double_callback(double value) {
    return value;
}

static uintptr_t xb9_host_scale_callback(uintptr_t value) {
    return value * 3u + 7u;
}

static uintptr_t xb9_host_recursive_callback(uintptr_t value) {
    if (value == 0u) return 1u;
    return g_recursive_entry(value - 1u) + 1u;
}

static DWORD WINAPI xb9_thread_probe_main(void *parameter) {
    xb9_thread_probe *probe = (xb9_thread_probe *)parameter;
    uintptr_t index;

    if (probe == NULL || probe->entry == NULL ||
        WaitForSingleObject(probe->start_event, INFINITE) != WAIT_OBJECT_0)
        return 1u;

    for (index = 0u; index < XB9_TEST_THREAD_ITERATIONS; ++index) {
        uintptr_t input = probe->base + index;
        uintptr_t expected = input * 3u + 7u;
        if (probe->entry(input) != expected) return 2u;
    }
    return 0u;
}

static int xb9_build_binding(
    xb9_sysv_amd64_entry_binding *binding,
    xb9_sysv_amd64_classification *argument_classification,
    xb9_sysv_amd64_argument_plan *argument_plan,
    xb9_sysv_amd64_signature_plan *signature,
    xb9_sysv_amd64_classification *return_classification,
    xb9_sysv_amd64_win64_value_kind *value_kind,
    xb9_sysv_amd64_win64_target target) {
    static const xb9_sysv_amd64_type pointer_type = {
        XB9_SYSV_AMD64_TYPE_POINTER, 8u, 8u, NULL, 0u, NULL, 0u, 0u
    };
    size_t stack_placement_count = 0u;

    if (xb9_sysv_amd64_classify_type(
            &pointer_type, 0u, argument_classification) !=
        XB9_SYSV_AMD64_CLASSIFIER_OK)
        return 0;
    if (xb9_sysv_amd64_classify_type(
            &pointer_type, 0u, return_classification) !=
        XB9_SYSV_AMD64_CLASSIFIER_OK)
        return 0;
    if (xb9_sysv_amd64_plan_signature(
            argument_classification, 1u, return_classification,
            argument_plan, 1u, NULL, 0u,
            &stack_placement_count, signature) !=
        XB9_SYSV_AMD64_SIGNATURE_PLANNER_OK)
        return 0;

    *value_kind = XB9_SYSV_AMD64_WIN64_VALUE_INTEGER;
    memset(binding, 0, sizeof(*binding));
    binding->target = target;
    binding->classifications = argument_classification;
    binding->argument_plans = argument_plan;
    binding->stack_placements = NULL;
    binding->stack_placement_count = stack_placement_count;
    binding->signature = signature;
    binding->return_classification = return_classification;
    binding->value_kinds = value_kind;
    binding->argument_count = 1u;
    return xb9_sysv_amd64_entry_binding_validate(binding) ==
           XB9_SYSV_AMD64_ENTRY_CAPTURE_OK;
}

static int test_binding_validation_and_wx_entry(void) {
    xb9_sysv_amd64_entry_binding binding, invalid_binding;
    xb9_sysv_amd64_classification argument_classification;
    xb9_sysv_amd64_argument_plan argument_plan;
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_classification return_classification;
    xb9_sysv_amd64_win64_value_kind value_kind;
    xb9_sysv_amd64_entry_thunk thunk = {0};
    xb9_guest_unary_entry entry;
    MEMORY_BASIC_INFORMATION info;

    CHECK(xb9_build_binding(
        &binding, &argument_classification, &argument_plan, &signature,
        &return_classification, &value_kind,
        (xb9_sysv_amd64_win64_target)xb9_host_scale_callback));
    CHECK(xb9_sysv_amd64_entry_binding_validate(&binding) ==
          XB9_SYSV_AMD64_ENTRY_CAPTURE_OK);

    invalid_binding = binding;
    invalid_binding.target = NULL;
    CHECK(xb9_sysv_amd64_entry_binding_validate(&invalid_binding) ==
          XB9_SYSV_AMD64_ENTRY_CAPTURE_INVALID_ARGUMENT);
    CHECK(xb9_sysv_amd64_entry_thunk_create(
        &invalid_binding, &thunk) == XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT);
    CHECK(thunk.entry_point == NULL && thunk.allocation_base == NULL &&
          thunk.allocation_size == 0u);

    CHECK(xb9_sysv_amd64_entry_thunk_create(&binding, &thunk) ==
          XB9_LONG_DOUBLE_THUNK_OK);
    CHECK(thunk.entry_point != NULL &&
          thunk.entry_point == thunk.allocation_base &&
          thunk.allocation_size != 0u);
    CHECK(VirtualQuery(thunk.entry_point, &info, sizeof(info)) != 0u);
    CHECK(info.State == MEM_COMMIT && info.Protect == PAGE_EXECUTE_READ);

    entry = (xb9_guest_unary_entry)thunk.entry_point;
    CHECK(entry(0u) == 7u);
    CHECK(entry(19u) == 64u);
    CHECK(entry((uintptr_t)0x12345678u) ==
          (uintptr_t)0x12345678u * 3u + 7u);

    CHECK(xb9_sysv_amd64_entry_thunk_destroy(&thunk) ==
          XB9_LONG_DOUBLE_THUNK_OK);
    CHECK(thunk.entry_point == NULL && thunk.allocation_base == NULL &&
          thunk.allocation_size == 0u);
    CHECK(xb9_sysv_amd64_entry_thunk_destroy(&thunk) ==
          XB9_LONG_DOUBLE_THUNK_OK);
    return 0;
}

static int test_same_thunk_concurrent_threads(void) {
    xb9_sysv_amd64_entry_binding binding;
    xb9_sysv_amd64_classification argument_classification, return_classification;
    xb9_sysv_amd64_argument_plan argument_plan;
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind value_kind;
    xb9_sysv_amd64_entry_thunk thunk = {0};
    xb9_guest_unary_entry entry;
    xb9_thread_probe probes[XB9_TEST_THREAD_COUNT];
    HANDLE threads[XB9_TEST_THREAD_COUNT];
    HANDLE start_event;
    DWORD wait_status, thread_result;
    size_t created = 0u, index;
    int ok = 0;

    memset(threads, 0, sizeof(threads));
    start_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (start_event == NULL) return 1;

    if (!xb9_build_binding(
            &binding, &argument_classification, &argument_plan, &signature,
            &return_classification, &value_kind,
            (xb9_sysv_amd64_win64_target)xb9_host_scale_callback))
        goto cleanup;
    if (xb9_sysv_amd64_entry_thunk_create(&binding, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        goto cleanup;
    entry = (xb9_guest_unary_entry)thunk.entry_point;

    for (index = 0u; index < XB9_TEST_THREAD_COUNT; ++index) {
        probes[index].entry = entry;
        probes[index].start_event = start_event;
        probes[index].base = (uintptr_t)(index + 1u) * 100000u;
        threads[index] = CreateThread(
            NULL, 0u, xb9_thread_probe_main, &probes[index], 0u, NULL);
        if (threads[index] == NULL) goto cleanup;
        ++created;
    }

    if (!SetEvent(start_event)) goto cleanup;
    wait_status = WaitForMultipleObjects(
        (DWORD)created, threads, TRUE, 30000u);
    if (wait_status != WAIT_OBJECT_0) goto cleanup;

    for (index = 0u; index < created; ++index) {
        if (!GetExitCodeThread(threads[index], &thread_result) ||
            thread_result != 0u)
            goto cleanup;
    }
    ok = 1;

cleanup:
    if (created != 0u) {
        (void)SetEvent(start_event);
        (void)WaitForMultipleObjects((DWORD)created, threads, TRUE, INFINITE);
        for (index = 0u; index < created; ++index) {
            if (threads[index] != NULL) CloseHandle(threads[index]);
        }
    }
    CloseHandle(start_event);
    if (xb9_sysv_amd64_entry_thunk_destroy(&thunk) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    return ok ? 0 : 1;
}

static int test_same_thunk_recursive_callback(void) {
    xb9_sysv_amd64_entry_binding binding;
    xb9_sysv_amd64_classification argument_classification, return_classification;
    xb9_sysv_amd64_argument_plan argument_plan;
    xb9_sysv_amd64_signature_plan signature;
    xb9_sysv_amd64_win64_value_kind value_kind;
    xb9_sysv_amd64_entry_thunk thunk = {0};
    int ok = 0;

    if (!xb9_build_binding(
            &binding, &argument_classification, &argument_plan, &signature,
            &return_classification, &value_kind,
            (xb9_sysv_amd64_win64_target)xb9_host_recursive_callback))
        return 1;
    if (xb9_sysv_amd64_entry_thunk_create(&binding, &thunk) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        return 1;

    g_recursive_entry = (xb9_guest_unary_entry)thunk.entry_point;
    if (g_recursive_entry(7u) == 8u) ok = 1;
    g_recursive_entry = NULL;

    if (xb9_sysv_amd64_entry_thunk_destroy(&thunk) !=
        XB9_LONG_DOUBLE_THUNK_OK)
        ok = 0;
    return ok ? 0 : 1;
}

int main(void) {
    int status;
    status = test_binding_validation_and_wx_entry(); if (status) return status;
    status = test_same_thunk_concurrent_threads(); if (status) return 100 + status;
    status = test_same_thunk_recursive_callback(); if (status) return 200 + status;
    puts("XB9_105_IMMUTABLE_PER_SYMBOL_BINDING_AND_WX_STUB_OK");
    puts("XB9_105_TLS_CONTEXTS_ISOLATE_CONCURRENT_THREADS_OK");
    puts("XB9_105_RECURSIVE_CALLBACK_USES_NESTED_TLS_CONTEXTS_OK");
    puts("XB9_105_GENERIC_ENTRY_MANAGER_LIFECYCLE_OK");
    return 0;
}
