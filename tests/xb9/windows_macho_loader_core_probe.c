#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "macho_loader_core.h"

typedef int (__cdecl *xb_fixture_entry)(void);
typedef struct { int first; int second; } xb_returns;

static xb_returns run_valid(const wchar_t *path) {
    HANDLE file = INVALID_HANDLE_VALUE;
    LARGE_INTEGER length;
    DWORD read_count = 0;
    uint8_t *bytes = NULL;
    xb_macho_loaded_image image;
    xb_returns result = { 0, 0 };
    union { void *pointer; xb_fixture_entry function; } entry;
    void *second_entry;

    memset(&image, 0, sizeof(image));
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return result;
    if (!GetFileSizeEx(file, &length) || length.QuadPart <= 0 ||
        (uint64_t)length.QuadPart > 64u * 1024u * 1024u) goto done;
    bytes = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)length.QuadPart);
    if (bytes == NULL) goto done;
    if (!ReadFile(file, bytes, (DWORD)length.QuadPart, &read_count, NULL) ||
        read_count != (DWORD)length.QuadPart) goto done;
    if (xb_macho_load_image(bytes, (size_t)length.QuadPart, &image) != XB_MACHO_OK)
        goto done;
    entry.pointer = (void *)image.entry_address;
    result.first = entry.function();
    second_entry = xb_macho_vm_address_to_host(
        &image, image.preferred_base + UINT64_C(0x1010));
    if (second_entry == NULL) goto done;
    entry.pointer = second_entry;
    result.second = entry.function();
done:
    xb_macho_unload_image(&image);
    if (bytes != NULL) HeapFree(GetProcessHeap(), 0, bytes);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return result;
}

static int run_rejected(const wchar_t *path) {
    HANDLE file = INVALID_HANDLE_VALUE;
    LARGE_INTEGER length;
    DWORD read_count = 0;
    uint8_t *bytes = NULL;
    xb_macho_loaded_image image;
    xb_macho_status status;
    int rejected_before_allocation = 0;

    memset(&image, 0, sizeof(image));
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    if (!GetFileSizeEx(file, &length) || length.QuadPart <= 0 ||
        (uint64_t)length.QuadPart > 64u * 1024u * 1024u) goto done;
    bytes = (uint8_t *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)length.QuadPart);
    if (bytes == NULL) goto done;
    if (!ReadFile(file, bytes, (DWORD)length.QuadPart, &read_count, NULL) ||
        read_count != (DWORD)length.QuadPart) goto done;
    status = xb_macho_load_image(bytes, (size_t)length.QuadPart, &image);
    rejected_before_allocation =
        status != XB_MACHO_OK && image.allocation_attempted == 0 &&
        image.allocation == NULL;
done:
    xb_macho_unload_image(&image);
    if (bytes != NULL) HeapFree(GetProcessHeap(), 0, bytes);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return rejected_before_allocation;
}

int wmain(int argc, wchar_t **argv) {
    xb_returns valid;
    int bad_offset;
    int truncated;
    int bad_target;
    int bad_protection;
    int oversized_span;
    if (argc != 7) return 2;
    valid = run_valid(argv[1]);
    bad_offset = run_rejected(argv[2]);
    truncated = run_rejected(argv[3]);
    bad_target = run_rejected(argv[4]);
    bad_protection = run_rejected(argv[5]);
    oversized_span = run_rejected(argv[6]);
    wprintf(L"{\"entry_42\":%d,\"entry_43\":%d,"
            L"\"bad_offset_rejected\":%ls,"
            L"\"truncated_rejected\":%ls,"
            L"\"bad_target_rejected\":%ls,"
            L"\"bad_protection_rejected\":%ls,\"oversized_span_rejected\":%ls}\n",
            valid.first, valid.second, bad_offset ? L"true" : L"false",
            truncated ? L"true" : L"false",
            bad_target ? L"true" : L"false",
            bad_protection ? L"true" : L"false",
            oversized_span ? L"true" : L"false");
    if (valid.first != 42 || valid.second != 43 ||
        !bad_offset || !truncated || !bad_target ||
        !bad_protection || !oversized_span) return 1;
    wprintf(L"XB9_17_WINDOWS_MACHO_LOADER_CORE_OK\n");
    return 0;
}
