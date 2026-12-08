#include "long_double_thunk_manager.h"

#include <stdint.h>
#include <string.h>

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
#include <windows.h>

#if defined(__clang__) || defined(__GNUC__)
#define XB9_ENTRY_THUNK_SYSV_ABI __attribute__((sysv_abi))
#else
#define XB9_ENTRY_THUNK_SYSV_ABI
#endif

typedef uintptr_t (XB9_ENTRY_THUNK_SYSV_ABI *xb9_sysv_tls_gateway)(void);
extern uintptr_t XB9_ENTRY_THUNK_SYSV_ABI
xb9_sysv_amd64_sysv_tls_entry_gateway(void);

enum { XB9_ENTRY_THUNK_CODE_SIZE = 23u };

static void xb9_entry_thunk_write_u64_le(uint8_t *destination,
                                         uint64_t value) {
    unsigned index;
    for (index = 0u; index < 8u; ++index)
        destination[index] = (uint8_t)(value >> (index * 8u));
}

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_create(
    const xb9_sysv_amd64_entry_binding *binding,
    xb9_sysv_amd64_entry_thunk *out_thunk) {
    SYSTEM_INFO system_info;
    uint8_t code[XB9_ENTRY_THUNK_CODE_SIZE] = {
        0x49u, 0xBAu, /* mov r10, imm64: immutable binding descriptor */
        0, 0, 0, 0, 0, 0, 0, 0,
        0x49u, 0xBBu, /* mov r11, imm64: shared TLS entry gateway */
        0, 0, 0, 0, 0, 0, 0, 0,
        0x41u, 0xFFu, 0xE3u /* jmp r11 */
    };
    xb9_sysv_tls_gateway gateway = xb9_sysv_amd64_sysv_tls_entry_gateway;
    uint64_t gateway_bits = 0u;
    void *allocation;
    DWORD previous_protection = 0u;
    size_t allocation_size;

    if (out_thunk == NULL)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;
    memset(out_thunk, 0, sizeof(*out_thunk));

    if (xb9_sysv_amd64_entry_binding_validate(binding) !=
        XB9_SYSV_AMD64_ENTRY_CAPTURE_OK)
        return XB9_LONG_DOUBLE_THUNK_INVALID_ARGUMENT;

    memcpy(&gateway_bits, &gateway, sizeof(gateway_bits));
    GetSystemInfo(&system_info);
    allocation_size = (size_t)system_info.dwPageSize;
    if (allocation_size < sizeof(code))
        return XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED;

    allocation = VirtualAlloc(NULL, allocation_size,
                              MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (allocation == NULL)
        return XB9_LONG_DOUBLE_THUNK_ALLOCATION_FAILED;

    xb9_entry_thunk_write_u64_le(
        code + 2u, (uint64_t)(uintptr_t)binding);
    xb9_entry_thunk_write_u64_le(code + 12u, gateway_bits);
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

xb9_long_double_thunk_status xb9_sysv_amd64_entry_thunk_destroy(
    xb9_sysv_amd64_entry_thunk *thunk) {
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

#endif
