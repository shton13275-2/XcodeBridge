#include "macho_dylib_file_resolver.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

typedef struct probe_fixture {
    const char *existing_path;
    const char *error_path;
    size_t calls;
} probe_fixture;

static xb_macho_file_probe_result fixture_probe(const char *path,
                                                 void *context) {
    probe_fixture *fixture = (probe_fixture *)context;
    ++fixture->calls;
    if (fixture->error_path != NULL &&
        strcmp(path, fixture->error_path) == 0)
        return XB_MACHO_FILE_PROBE_ERROR;
    if (fixture->existing_path != NULL &&
        strcmp(path, fixture->existing_path) == 0)
        return XB_MACHO_FILE_FOUND;
    return XB_MACHO_FILE_NOT_FOUND;
}

int main(void) {
    xb_macho_path_candidate candidates[3];
    xb_macho_path_candidate selected;
    probe_fixture fixture;
    size_t selected_index = 99u;

    memset(candidates, 0, sizeof(candidates));
    memcpy(candidates[0].path, "C:/MacRoot/Frameworks/First.dylib", sizeof("C:/MacRoot/Frameworks/First.dylib"));
    candidates[0].runpath_index = 0u;
    memcpy(candidates[1].path, "C:/MacRoot/PlugIns/Second.dylib", sizeof("C:/MacRoot/PlugIns/Second.dylib"));
    candidates[1].runpath_index = 1u;
    memcpy(candidates[2].path, "C:/MacRoot/System/Third.dylib", sizeof("C:/MacRoot/System/Third.dylib"));
    candidates[2].runpath_index = 2u;

    memset(&selected, 0xA5, sizeof(selected));
    fixture.existing_path = candidates[1].path;
    fixture.error_path = NULL;
    fixture.calls = 0u;
    if (xb_macho_select_existing_dylib_candidate(
            candidates, 3u, fixture_probe, &fixture, &selected,
            &selected_index) != XB_MACHO_FILE_RESOLVER_OK ||
        selected_index != 1u || fixture.calls != 2u ||
        strcmp(selected.path, candidates[1].path) != 0 ||
        selected.runpath_index != 1u)
        return 1;

    memset(&selected, 0xA5, sizeof(selected));
    fixture.existing_path = NULL;
    fixture.calls = 0u;
    selected_index = 99u;
    if (xb_macho_select_existing_dylib_candidate(
            candidates, 3u, fixture_probe, &fixture, &selected,
            &selected_index) != XB_MACHO_FILE_RESOLVER_NOT_FOUND ||
        selected_index != SIZE_MAX || fixture.calls != 3u ||
        ((const unsigned char *)&selected)[0] != 0xA5u)
        return 2;

    fixture.existing_path = candidates[2].path;
    fixture.error_path = candidates[1].path;
    fixture.calls = 0u;
    selected_index = 99u;
    if (xb_macho_select_existing_dylib_candidate(
            candidates, 3u, fixture_probe, &fixture, &selected,
            &selected_index) != XB_MACHO_FILE_RESOLVER_PROBE_FAILED ||
        selected_index != SIZE_MAX || fixture.calls != 2u ||
        ((const unsigned char *)&selected)[0] != 0xA5u)
        return 3;

    fixture.error_path = NULL;
    if (xb_macho_select_existing_dylib_candidate(
            candidates, 0u, fixture_probe, &fixture, &selected,
            &selected_index) != XB_MACHO_FILE_RESOLVER_NO_CANDIDATE)
        return 4;

    memset(&candidates[1], 'X', sizeof(candidates[1]));
    fixture.existing_path = NULL;
    fixture.calls = 0u;
    if (xb_macho_select_existing_dylib_candidate(
            candidates, 3u, fixture_probe, &fixture, &selected,
            &selected_index) != XB_MACHO_FILE_RESOLVER_MALFORMED_CANDIDATE ||
        selected_index != SIZE_MAX || fixture.calls != 1u)
        return 5;

#ifdef _WIN32
    {
        WCHAR temporary_directory[MAX_PATH];
        WCHAR temporary_file[MAX_PATH];
        char utf8_file[XB_MACHO_PATH_CAPACITY];
        DWORD directory_length = GetTempPathW(MAX_PATH, temporary_directory);
        if (directory_length == 0u || directory_length >= MAX_PATH ||
            GetTempFileNameW(temporary_directory, L"xb9", 0u,
                temporary_file) == 0u)
            return 6;
        if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                temporary_file, -1, utf8_file, (int)sizeof(utf8_file),
                NULL, NULL) == 0) {
            (void)DeleteFileW(temporary_file);
            return 7;
        }
        memset(candidates, 0, sizeof(candidates));
        strcpy_s(candidates[0].path, sizeof(candidates[0].path), utf8_file);
        strcat_s(candidates[0].path, sizeof(candidates[0].path), ".not-found");
        strcpy_s(candidates[1].path, sizeof(candidates[1].path), utf8_file);
        fixture.calls = 0u;
        if (xb_macho_select_existing_dylib_candidate(
                candidates, 2u, xb_macho_windows_file_probe, NULL,
                &selected, &selected_index) != XB_MACHO_FILE_RESOLVER_OK ||
            selected_index != 1u || fixture.calls != 0u ||
            strcmp(selected.path, utf8_file) != 0) {
            (void)DeleteFileW(temporary_file);
            return 8;
        }
        (void)DeleteFileW(temporary_file);
    }
#endif

    puts("XB9_27_MACHO_DYLIB_FILE_RESOLVER_OK");
    return 0;
}
