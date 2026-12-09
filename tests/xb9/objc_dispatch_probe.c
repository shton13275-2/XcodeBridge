#include "objc_dispatch.h"

#include <stdio.h>
#include <string.h>
#include <windows.h>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

enum {
    XB9_TEST_SELECTOR_OVERRIDE = 0x101u,
    XB9_TEST_SELECTOR_INHERITED = 0x102u,
    XB9_TEST_SELECTOR_RECURSIVE = 0x103u,
    XB9_TEST_THREAD_COUNT = 4u,
    XB9_TEST_THREAD_ITERATIONS = 128u
};

typedef uintptr_t (XB9_OBJC_SYSV_ABI *xb9_test_message_entry)(
    uintptr_t receiver, uintptr_t selector, uintptr_t first_integer,
    double first_float, uintptr_t second_integer, double second_float,
    uintptr_t third_integer, uintptr_t fourth_integer,
    uintptr_t stack_integer);

static xb9_test_message_entry g_recursive_entry;

static uintptr_t XB9_OBJC_SYSV_ABI xb9_base_implementation(
    uintptr_t receiver, uintptr_t selector, uintptr_t first_integer,
    double first_float, uintptr_t second_integer, double second_float,
    uintptr_t third_integer, uintptr_t fourth_integer,
    uintptr_t stack_integer) {
    (void)first_float;
    (void)second_integer;
    (void)second_float;
    (void)third_integer;
    (void)fourth_integer;
    return (uintptr_t)0xB000u + receiver + selector + first_integer +
           stack_integer;
}

static uintptr_t XB9_OBJC_SYSV_ABI xb9_derived_implementation(
    uintptr_t receiver, uintptr_t selector, uintptr_t first_integer,
    double first_float, uintptr_t second_integer, double second_float,
    uintptr_t third_integer, uintptr_t fourth_integer,
    uintptr_t stack_integer) {
    return receiver + selector + first_integer + second_integer +
           third_integer + fourth_integer + stack_integer +
           (uintptr_t)(first_float * 100.0) +
           (uintptr_t)(second_float * 100.0);
}

static uintptr_t XB9_OBJC_SYSV_ABI xb9_recursive_implementation(
    uintptr_t receiver, uintptr_t selector, uintptr_t depth,
    double first_float, uintptr_t second_integer, double second_float,
    uintptr_t third_integer, uintptr_t fourth_integer,
    uintptr_t stack_integer) {
    if (depth == 0u) return 1u;
    if (g_recursive_entry == NULL) return 0u;
    return g_recursive_entry(
        receiver, selector, depth - 1u, first_float, second_integer,
        second_float, third_integer, fourth_integer, stack_integer) + 1u;
}

static const xb9_objc_method g_base_methods[] = {
    { XB9_TEST_SELECTOR_OVERRIDE, (xb9_objc_imp)xb9_base_implementation },
    { XB9_TEST_SELECTOR_INHERITED, (xb9_objc_imp)xb9_base_implementation }
};

static const xb9_objc_method g_derived_methods[] = {
    { XB9_TEST_SELECTOR_OVERRIDE, (xb9_objc_imp)xb9_derived_implementation },
    { XB9_TEST_SELECTOR_RECURSIVE, (xb9_objc_imp)xb9_recursive_implementation }
};

static const xb9_objc_class g_base_class = {
    "XB9Base", NULL, g_base_methods,
    sizeof(g_base_methods) / sizeof(g_base_methods[0]), 0u, 0u
};

static const xb9_objc_class g_derived_class = {
    "XB9Derived", &g_base_class, g_derived_methods,
    sizeof(g_derived_methods) / sizeof(g_derived_methods[0]), 0u, 0u
};

static const xb9_objc_class *const g_classes[] = {
    &g_base_class, &g_derived_class
};

static const xb9_objc_object_class g_objects[] = {
    { (uintptr_t)0x1001u, &g_derived_class }
};

static const xb9_objc_registry g_registry = {
    g_classes, sizeof(g_classes) / sizeof(g_classes[0]),
    g_objects, sizeof(g_objects) / sizeof(g_objects[0]),
    NULL, 0u, NULL, 0u, NULL, NULL
};

typedef struct xb9_thread_probe {
    xb9_test_message_entry entry;
    uintptr_t base;
} xb9_thread_probe;

static uintptr_t xb9_expected_derived(
    uintptr_t receiver, uintptr_t first_integer, uintptr_t second_integer,
    uintptr_t third_integer, uintptr_t fourth_integer,
    uintptr_t stack_integer) {
    return receiver + (uintptr_t)XB9_TEST_SELECTOR_OVERRIDE +
           first_integer + second_integer + third_integer + fourth_integer +
           stack_integer + 150u + 225u;
}

static DWORD WINAPI xb9_dispatch_thread_main(void *parameter) {
    xb9_thread_probe *probe = (xb9_thread_probe *)parameter;
    uintptr_t index;
    if (probe == NULL || probe->entry == NULL) return 1u;
    for (index = 0u; index < XB9_TEST_THREAD_ITERATIONS; ++index) {
        uintptr_t first = probe->base + index;
        uintptr_t actual = probe->entry(
            (uintptr_t)0x1001u, XB9_TEST_SELECTOR_OVERRIDE,
            first, 1.5, 22u, 2.25, 33u, 44u, 55u);
        if (actual != xb9_expected_derived(
                (uintptr_t)0x1001u, first, 22u, 33u, 44u, 55u))
            return 2u;
    }
    return 0u;
}

static int test_registry_and_direct_resolution(void) {
    xb9_objc_imp implementation = NULL;
    xb9_objc_super super_record = {
        (uintptr_t)0x1001u, &g_derived_class
    };

    CHECK(xb9_objc_registry_validate(&g_registry) == XB9_OBJC_DISPATCH_OK);
    CHECK(xb9_objc_runtime_resolve(
        &g_registry, (uintptr_t)0x1001u, XB9_TEST_SELECTOR_OVERRIDE,
        &implementation) == XB9_OBJC_DISPATCH_OK);
    CHECK(implementation == (xb9_objc_imp)xb9_derived_implementation);

    CHECK(xb9_objc_runtime_resolve(
        &g_registry, (uintptr_t)0x1001u, XB9_TEST_SELECTOR_INHERITED,
        &implementation) == XB9_OBJC_DISPATCH_OK);
    CHECK(implementation == (xb9_objc_imp)xb9_base_implementation);

    CHECK(xb9_objc_runtime_resolve_super2(
        &g_registry, &super_record, XB9_TEST_SELECTOR_OVERRIDE,
        &implementation) == XB9_OBJC_DISPATCH_OK);
    CHECK(implementation == (xb9_objc_imp)xb9_base_implementation);

    CHECK(xb9_objc_runtime_resolve(
        &g_registry, 0u, XB9_TEST_SELECTOR_OVERRIDE, &implementation) ==
        XB9_OBJC_DISPATCH_NIL_RECEIVER);
    CHECK(implementation == NULL);

    CHECK(xb9_objc_runtime_resolve(
        &g_registry, (uintptr_t)0x1001u, (uintptr_t)0x999u,
        &implementation) == XB9_OBJC_DISPATCH_METHOD_NOT_FOUND);
    CHECK(implementation == NULL);
    return 0;
}

static int test_gateway_and_thunk_lifecycle(void) {
    xb9_objc_dispatch_binding ordinary_binding = {
        &g_registry, XB9_OBJC_DISPATCH_ORDINARY
    };
    xb9_objc_dispatch_binding super_binding = {
        &g_registry, XB9_OBJC_DISPATCH_SUPER2
    };
    xb9_objc_super super_record = {
        (uintptr_t)0x1001u, &g_derived_class
    };
    xb9_objc_dispatch_thunk ordinary_thunk = {0};
    xb9_objc_dispatch_thunk super_thunk = {0};
    xb9_test_message_entry ordinary_entry, super_entry;
    MEMORY_BASIC_INFORMATION memory_info;
    uintptr_t actual, expected;

    CHECK(xb9_objc_dispatch_binding_validate(&ordinary_binding) ==
          XB9_OBJC_DISPATCH_OK);
    CHECK(xb9_objc_dispatch_thunk_create(&ordinary_binding, &ordinary_thunk) ==
          XB9_OBJC_DISPATCH_THUNK_OK);
    CHECK(xb9_objc_dispatch_thunk_create(&super_binding, &super_thunk) ==
          XB9_OBJC_DISPATCH_THUNK_OK);

    CHECK(ordinary_thunk.entry_point != NULL &&
          ordinary_thunk.entry_point == ordinary_thunk.allocation_base);
    CHECK(VirtualQuery(ordinary_thunk.entry_point, &memory_info,
                       sizeof(memory_info)) != 0u);
    CHECK(memory_info.State == MEM_COMMIT &&
          memory_info.Protect == PAGE_EXECUTE_READ);

    ordinary_entry = (xb9_test_message_entry)ordinary_thunk.entry_point;
    super_entry = (xb9_test_message_entry)super_thunk.entry_point;

    expected = xb9_expected_derived(
        (uintptr_t)0x1001u, 11u, 22u, 33u, 44u, 55u);
    actual = ordinary_entry(
        (uintptr_t)0x1001u, XB9_TEST_SELECTOR_OVERRIDE,
        11u, 1.5, 22u, 2.25, 33u, 44u, 55u);
    CHECK(actual == expected);

    actual = ordinary_entry(
        (uintptr_t)0x1001u, XB9_TEST_SELECTOR_INHERITED,
        11u, 1.5, 22u, 2.25, 33u, 44u, 55u);
    CHECK(actual == (uintptr_t)0xB000u + (uintptr_t)0x1001u +
                    XB9_TEST_SELECTOR_INHERITED + 11u + 55u);

    actual = super_entry(
        (uintptr_t)&super_record, XB9_TEST_SELECTOR_OVERRIDE,
        11u, 1.5, 22u, 2.25, 33u, 44u, 55u);
    CHECK(actual == (uintptr_t)0xB000u + (uintptr_t)0x1001u +
                    XB9_TEST_SELECTOR_OVERRIDE + 11u + 55u);

    CHECK(ordinary_entry(
        0u, XB9_TEST_SELECTOR_OVERRIDE,
        11u, 1.5, 22u, 2.25, 33u, 44u, 55u) == 0u);
    CHECK(ordinary_entry(
        (uintptr_t)0xDEADu, XB9_TEST_SELECTOR_OVERRIDE,
        11u, 1.5, 22u, 2.25, 33u, 44u, 55u) == 0u);
    CHECK(ordinary_entry(
        (uintptr_t)0x1001u, (uintptr_t)0x999u,
        11u, 1.5, 22u, 2.25, 33u, 44u, 55u) == 0u);

    g_recursive_entry = ordinary_entry;
    CHECK(ordinary_entry(
        (uintptr_t)0x1001u, XB9_TEST_SELECTOR_RECURSIVE,
        5u, 1.5, 22u, 2.25, 33u, 44u, 55u) == 6u);
    g_recursive_entry = NULL;

    CHECK(xb9_objc_dispatch_thunk_destroy(&super_thunk) ==
          XB9_OBJC_DISPATCH_THUNK_OK);
    CHECK(xb9_objc_dispatch_thunk_destroy(&ordinary_thunk) ==
          XB9_OBJC_DISPATCH_THUNK_OK);
    CHECK(ordinary_thunk.entry_point == NULL &&
          ordinary_thunk.allocation_base == NULL &&
          ordinary_thunk.allocation_size == 0u);
    return 0;
}

static int test_concurrent_dispatch(void) {
    xb9_objc_dispatch_binding binding = {
        &g_registry, XB9_OBJC_DISPATCH_ORDINARY
    };
    xb9_objc_dispatch_thunk thunk = {0};
    xb9_test_message_entry entry;
    xb9_thread_probe probes[XB9_TEST_THREAD_COUNT];
    HANDLE threads[XB9_TEST_THREAD_COUNT];
    DWORD wait_status, thread_result;
    size_t created = 0u, index;
    int ok = 0;

    memset(threads, 0, sizeof(threads));
    if (xb9_objc_dispatch_thunk_create(&binding, &thunk) !=
        XB9_OBJC_DISPATCH_THUNK_OK)
        return 1;
    entry = (xb9_test_message_entry)thunk.entry_point;

    for (index = 0u; index < XB9_TEST_THREAD_COUNT; ++index) {
        probes[index].entry = entry;
        probes[index].base = (uintptr_t)(index + 1u) * 10000u;
        threads[index] = CreateThread(
            NULL, 0u, xb9_dispatch_thread_main, &probes[index], 0u, NULL);
        if (threads[index] == NULL) goto cleanup;
        ++created;
    }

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
        (void)WaitForMultipleObjects((DWORD)created, threads, TRUE, INFINITE);
        for (index = 0u; index < created; ++index) {
            if (threads[index] != NULL) CloseHandle(threads[index]);
        }
    }
    if (xb9_objc_dispatch_thunk_destroy(&thunk) !=
        XB9_OBJC_DISPATCH_THUNK_OK)
        ok = 0;
    return ok ? 0 : 1;
}

int main(void) {
    int status;
    status = test_registry_and_direct_resolution();
    if (status != 0) return status;

    status = test_gateway_and_thunk_lifecycle();
    if (status != 0) return 100 + status;

    status = test_concurrent_dispatch();
    if (status != 0) return 200 + status;

    puts("XB9_117_IMMUTABLE_CLASS_METHOD_REGISTRY_OK");
    puts("XB9_117_SYSV_ARGUMENT_STATE_AND_STACK_TAIL_TRANSFER_OK");
    puts("XB9_117_SUPER2_LOOKUP_STARTS_AT_SUPERCLASS_OK");
    puts("XB9_117_NIL_RECURSIVE_AND_CONCURRENT_DISPATCH_OK");
    puts("XB9_117_WX_DISPATCH_THUNK_LIFECYCLE_OK");
    return 0;
}
