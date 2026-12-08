#include "long_double_thunk_manager.h"

#include <stdint.h>
#include <string.h>

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
#include <windows.h>

#if defined(__clang__) || defined(__GNUC__)
#define XB9_THUNK_SYSV_ABI __attribute__((sysv_abi))
#else
/* MSVC only takes this symbol's address; generated code enters it with SysV. */
#define XB9_THUNK_SYSV_ABI
#endif

typedef void (XB9_THUNK_SYSV_ABI *xb9_sysv_gateway_entry)(void);

extern void XB9_THUNK_SYSV_ABI xb9_sysv_ext80_unary_double_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_pointer_unary_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_pointer_binary_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_pointer_quad_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_pointer_septenary_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_pointer_double_pointer_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_mixed_aggregate_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_mixed_aggregate_return_gateway(void);
extern void XB9_THUNK_SYSV_ABI xb9_sysv_mixed_aggregate_roundtrip_gateway(void);
extern uintptr_t XB9_THUNK_SYSV_ABI
xb9_sysv_amd64_sysv_tls_entry_gateway(void);

_Static_assert(sizeof(xb9_long_double_win64_callback) == sizeof(uint64_t),
               "Win64 callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_pointer_unary_win64_callback) == sizeof(uint64_t),
               "Win64 pointer callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_pointer_binary_win64_callback) == sizeof(uint64_t),
               "Win64 binary pointer callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_pointer_quad_win64_callback) == sizeof(uint64_t),
               "Win64 quad pointer callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_pointer_septenary_win64_callback) == sizeof(uint64_t),
               "Win64 septenary pointer callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_pointer_double_pointer_win64_callback) == sizeof(uint64_t),
               "Win64 mixed integer/floating callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_mixed_aggregate_argument) == 16u,
               "XB9-95 aggregate argument must be exactly 16 bytes");
_Static_assert(offsetof(xb9_sysv_mixed_aggregate_argument, integer) == 8u,
               "XB9-95 INTEGER field must occupy the second eightbyte");
_Static_assert(sizeof(xb9_sysv_mixed_aggregate_win64_callback) == sizeof(uint64_t),
               "Win64 aggregate callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_mixed_aggregate_return_win64_callback) ==
                   sizeof(uint64_t),
               "Win64 aggregate-return callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_mixed_aggregate_roundtrip_win64_callback) ==
                   sizeof(uint64_t),
               "Win64 aggregate round-trip callback pointers must be 64-bit");
_Static_assert(sizeof(xb9_sysv_gateway_entry) == sizeof(uint64_t),
               "SysV gateway pointers must be 64-bit");

/* mov r11, imm64; mov r10, imm64; jmp r10.
 * R10 and R11 are caller-saved in both x64 ABIs. The common gateway consumes
 * the callback address from R11 and preserves Win64 nonvolatile registers. */
enum { XB9_THUNK_CODE_SIZE = 23 };

static void xb9_write_u64_le(uint8_t *destination, uint64_t value) {
    unsigned i;
    for (i = 0u; i < 8u; ++i)
        destination[i] = (uint8_t)(value >> (i * 8u));
}

static xb9_long_double_thunk_status xb9_create_dynamic_thunk(
    uint64_t callback_bits,
    xb9_sysv_gateway_entry gateway,
    xb9_long_double_sysv_ext80_thunk *out_thunk) {
    SYSTEM_INFO system_info;
    uint8_t code[XB9_THUNK_CODE_SIZE] = {
        0x49u, 0xBBu, /* mov r11, imm64 */
        0, 0, 0, 0, 0, 0, 0, 0,
        0x49u, 0xBAu, /* mov r10, imm64 */
        0, 0, 0, 0, 0, 0, 0, 0,
        0x41u, 0xFFu, 0xE2u /* jmp r10 */
    };
    uint64_t gateway_bits = 0u;
    void *allocation;
    DWORD previous_protection = 0u;
    size_t allocation_size;

    if (out_thunk == NULL || gateway == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memset(out_thunk, 0, sizeof(*out_thunk));
    memcpy(&gateway_bits, &gateway, sizeof(gateway_bits));

    GetSystemInfo(&system_info);
    allocation_size = (size_t)system_info.dwPageSize;
    if (allocation_size < sizeof(code))
        return XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED;

    allocation = VirtualAlloc(NULL, allocation_size,
                              MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (allocation == NULL)
        return XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED;

    xb9_write_u64_le(code + 2u, callback_bits);
    xb9_write_u64_le(code + 12u, gateway_bits);
    memcpy(allocation, code, sizeof(code));

    /* Enforce W^X: the published page is executable but never writable. */
    if (!VirtualProtect(allocation, allocation_size, PAGE_EXECUTE_READ,
                        &previous_protection)) {
        (void)VirtualFree(allocation, 0u, MEM_RELEASE);
        return XB9_LONG_DOUBLE_THUNK_PROTECTION_FAILED;
    }

    if (!FlushInstructionCache(GetCurrentProcess(), allocation,
                               sizeof(code))) {
        (void)VirtualFree(allocation, 0u, MEM_RELEASE);
        return XB9_LONG_DOUBLE_THUNK_CACHE_FLUSH_FAILED;
    }

    out_thunk->entry_point = allocation;
    out_thunk->allocation_base = allocation;
    out_thunk->allocation_size = allocation_size;
    return XB9_LONG_DOUBLE_THUNK_OK;
}

static xb9_long_double_thunk_status xb9_create_bound_entry_thunk(
    const xb9_sysv_amd64_entry_binding *binding,
    xb9_long_double_sysv_ext80_thunk *out_thunk) {
    SYSTEM_INFO system_info;
    uint8_t code[XB9_THUNK_CODE_SIZE] = {
        0x49u, 0xBAu, /* mov r10, imm64: immutable entry binding */
        0, 0, 0, 0, 0, 0, 0, 0,
        0x49u, 0xBBu, /* mov r11, imm64: shared TLS entry gateway */
        0, 0, 0, 0, 0, 0, 0, 0,
        0x41u, 0xFFu, 0xE3u /* jmp r11 */
    };
    xb9_sysv_gateway_entry gateway =
        (xb9_sysv_gateway_entry)xb9_sysv_amd64_sysv_tls_entry_gateway;
    uint64_t gateway_bits = 0u;
    void *allocation;
    DWORD previous_protection = 0u;
    size_t allocation_size;

    if (binding == NULL || out_thunk == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memset(out_thunk, 0, sizeof(*out_thunk));
    memcpy(&gateway_bits, &gateway, sizeof(gateway_bits));

    GetSystemInfo(&system_info);
    allocation_size = (size_t)system_info.dwPageSize;
    if (allocation_size < sizeof(code))
        return XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED;

    allocation = VirtualAlloc(NULL, allocation_size,
                              MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (allocation == NULL)
        return XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED;

    xb9_write_u64_le(code + 2u, (uint64_t)(uintptr_t)binding);
    xb9_write_u64_le(code + 12u, gateway_bits);
    memcpy(allocation, code, sizeof(code));

    if (!VirtualProtect(allocation, allocation_size, PAGE_EXECUTE_READ,
                        &previous_protection)) {
        (void)VirtualFree(allocation, 0u, MEM_RELEASE);
        return XB9_LONG_DOUBLE_THUNK_PROTECTION_FAILED;
    }
    if (!FlushInstructionCache(GetCurrentProcess(), allocation,
                               sizeof(code))) {
        (void)VirtualFree(allocation, 0u, MEM_RELEASE);
        return XB9_LONG_DOUBLE_THUNK_CACHE_FLUSH_FAILED;
    }

    out_thunk->entry_point = allocation;
    out_thunk->allocation_base = allocation;
    out_thunk->allocation_size = allocation_size;
    return XB9_LONG_DOUBLE_THUNK_OK;
}

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_create(
    const xb9_sysv_amd64_entry_binding *binding,
    xb9_sysv_amd64_entry_thunk *out_thunk) {
    if (out_thunk == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memset(out_thunk, 0, sizeof(*out_thunk));
    if (xb9_sysv_amd64_entry_binding_validate(binding) !=
        XB9_SYSV_AMD64_ENTRY_CAPTURE_OK)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    return xb9_create_bound_entry_thunk(binding, out_thunk);
}

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_destroy(
    xb9_sysv_amd64_entry_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_create(
    xb9_long_double_win64_callback callback,
    xb9_long_double_sysv_ext80_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_ext80_unary_double_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_unary_thunk_create(
    xb9_sysv_pointer_unary_win64_callback callback,
    xb9_sysv_pointer_unary_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_pointer_unary_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_binary_thunk_create(
    xb9_sysv_pointer_binary_win64_callback callback,
    xb9_sysv_pointer_binary_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_pointer_binary_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_quad_thunk_create(
    xb9_sysv_pointer_quad_win64_callback callback,
    xb9_sysv_pointer_quad_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_pointer_quad_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_septenary_thunk_create(
    xb9_sysv_pointer_septenary_win64_callback callback,
    xb9_sysv_pointer_septenary_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_pointer_septenary_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_double_pointer_thunk_create(
    xb9_sysv_pointer_double_pointer_win64_callback callback,
    xb9_sysv_pointer_double_pointer_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_pointer_double_pointer_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_thunk_create(
    xb9_sysv_mixed_aggregate_win64_callback callback,
    xb9_sysv_mixed_aggregate_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway = xb9_sysv_mixed_aggregate_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_return_thunk_create(
    xb9_sysv_mixed_aggregate_return_win64_callback callback,
    xb9_sysv_mixed_aggregate_return_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway =
        xb9_sysv_mixed_aggregate_return_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_return_thunk_destroy(
    xb9_sysv_mixed_aggregate_return_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_roundtrip_thunk_create(
    xb9_sysv_mixed_aggregate_roundtrip_win64_callback callback,
    xb9_sysv_mixed_aggregate_roundtrip_thunk *out_thunk) {
    uint64_t callback_bits = 0u;
    xb9_sysv_gateway_entry gateway =
        xb9_sysv_mixed_aggregate_roundtrip_gateway;
    if (out_thunk == NULL || callback == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memcpy(&callback_bits, &callback, sizeof(callback_bits));
    return xb9_create_dynamic_thunk(callback_bits, gateway, out_thunk);
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_roundtrip_thunk_destroy(
    xb9_sysv_mixed_aggregate_roundtrip_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_destroy(
    xb9_long_double_sysv_ext80_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    if (thunk->entry_point == NULL || thunk->allocation_base == NULL ||
        thunk->entry_point != thunk->allocation_base ||
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (!VirtualFree(thunk->allocation_base, 0u, MEM_RELEASE))
        return XB9_LONG_DOUBLE_THUNK_RELEASE_FAILED;
    memset(thunk, 0, sizeof(*thunk));
    return XB9_LONG_DOUBLE_THUNK_OK;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_unary_thunk_destroy(
    xb9_sysv_pointer_unary_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_binary_thunk_destroy(
    xb9_sysv_pointer_binary_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_quad_thunk_destroy(
    xb9_sysv_pointer_quad_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_septenary_thunk_destroy(
    xb9_sysv_pointer_septenary_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_sysv_pointer_double_pointer_thunk_destroy(
    xb9_sysv_pointer_double_pointer_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_thunk_destroy(
    xb9_sysv_mixed_aggregate_thunk *thunk) {
    return xb9_long_double_sysv_ext80_thunk_destroy(thunk);
}

#else

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_create(
    const xb9_sysv_amd64_entry_binding *binding,
    xb9_sysv_amd64_entry_thunk *out_thunk) {
    (void)binding;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_destroy(
    xb9_sysv_amd64_entry_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_create(
    xb9_long_double_win64_callback callback,
    xb9_long_double_sysv_ext80_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_long_double_sysv_ext80_thunk_destroy(
    xb9_long_double_sysv_ext80_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_unary_thunk_create(
    xb9_sysv_pointer_unary_win64_callback callback,
    xb9_sysv_pointer_unary_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_unary_thunk_destroy(
    xb9_sysv_pointer_unary_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_binary_thunk_create(
    xb9_sysv_pointer_binary_win64_callback callback,
    xb9_sysv_pointer_binary_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_binary_thunk_destroy(
    xb9_sysv_pointer_binary_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_quad_thunk_create(
    xb9_sysv_pointer_quad_win64_callback callback,
    xb9_sysv_pointer_quad_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_quad_thunk_destroy(
    xb9_sysv_pointer_quad_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_septenary_thunk_create(
    xb9_sysv_pointer_septenary_win64_callback callback,
    xb9_sysv_pointer_septenary_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_septenary_thunk_destroy(
    xb9_sysv_pointer_septenary_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_double_pointer_thunk_create(
    xb9_sysv_pointer_double_pointer_win64_callback callback,
    xb9_sysv_pointer_double_pointer_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_pointer_double_pointer_thunk_destroy(
    xb9_sysv_pointer_double_pointer_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_thunk_create(
    xb9_sysv_mixed_aggregate_win64_callback callback,
    xb9_sysv_mixed_aggregate_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_thunk_destroy(
    xb9_sysv_mixed_aggregate_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_return_thunk_create(
    xb9_sysv_mixed_aggregate_return_win64_callback callback,
    xb9_sysv_mixed_aggregate_return_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_return_thunk_destroy(
    xb9_sysv_mixed_aggregate_return_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_roundtrip_thunk_create(
    xb9_sysv_mixed_aggregate_roundtrip_win64_callback callback,
    xb9_sysv_mixed_aggregate_roundtrip_thunk *out_thunk) {
    (void)callback;
    if (out_thunk != NULL) memset(out_thunk, 0, sizeof(*out_thunk));
    return out_thunk == NULL
        ? XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT
        : XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

xb9_long_double_thunk_status
xb9_sysv_mixed_aggregate_roundtrip_thunk_destroy(
    xb9_sysv_mixed_aggregate_roundtrip_thunk *thunk) {
    if (thunk == NULL) return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    if (thunk->entry_point == NULL && thunk->allocation_base == NULL &&
        thunk->allocation_size == 0u)
        return XB9_LONG_DOUBLE_THUNK_OK;
    return XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM;
}

#endif

const char *xb9_long_double_thunk_status_name(
    xb9_long_double_thunk_status status) {
    switch (status) {
    case XB9_LONG_DOUBLE_THUNK_OK: return "ok";
    case XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT: return "invalid_argument";
    case XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED: return "allocation_failed";
    case XB9_LONG_DOUBLE_THUNK_PROTECTION_FAILED: return "protection_failed";
    case XB9_LONG_DOUBLE_THUNK_CACHE_FLUSH_FAILED: return "cache_flush_failed";
    case XB9_LONG_DOUBLE_THUNK_RELEASE_FAILED: return "release_failed";
    case XB9_LONG_DOUBLE_THUNK_UNSUPPORTED_PLATFORM: return "unsupported_platform";
    default: return "unknown";
    }
}
