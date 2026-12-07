#include "macho_file_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#error This bundle scanner currently requires the Windows filesystem API.
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#define XB_SCAN_MAX_DEPTH 64u
#define XB_SCAN_MAX_FILES 200000u
#define XB_SCAN_MAX_MACHO 20000u
#define XB_SCAN_PATH_CAPACITY 32768u

typedef struct xb_scan_state {
    size_t files_seen;
    size_t macho_seen;
    size_t errors;
    int first_item;
    int stopped;
} xb_scan_state;

static void json_string(const char *s) {
    const unsigned char *p = (const unsigned char *)s;
    putchar('"');
    while (*p != 0u) {
        unsigned char c = *p++;
        if (c == '"' || c == '\\') { putchar('\\'); putchar((int)c); }
        else if (c >= 0x20u && c <= 0x7eu) putchar((int)c);
        else printf("\\u%04x", (unsigned int)c);
    }
    putchar('"');
}

static int wide_to_utf8(const wchar_t *wide, char *out, int capacity) {
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1,
                                out, capacity, NULL, NULL);
    return n > 0;
}

static int is_macho_candidate(const wchar_t *path) {
    HANDLE h;
    unsigned char magic[4];
    DWORD got = 0u;
    int yes = 0;
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE |
                    FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (ReadFile(h, magic, sizeof(magic), &got, NULL) && got == sizeof(magic)) {
        /* MH_MAGIC_64 little-endian and FAT/FAT64 big-endian signatures. */
        yes = (magic[0] == 0xcfu && magic[1] == 0xfau &&
               magic[2] == 0xedu && magic[3] == 0xfeu) ||
              (magic[0] == 0xcau && magic[1] == 0xfeu &&
               (magic[2] == 0xbau || magic[2] == 0xbfu) &&
               magic[3] == 0xbeu);
    }
    CloseHandle(h);
    return yes;
}

static void emit_macho(const wchar_t *wide_path, xb_scan_state *state, uint32_t cpu_type) {
    char path[XB_SCAN_PATH_CAPACITY];
    xb_dylib_dependency deps[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    char rpaths[XB_DYLIB_METADATA_MAX_RPATHS][XB_DYLIB_METADATA_NAME_CAPACITY];
    size_t dep_count = 0u, rpath_count = 0u, i;
    uint64_t slice_offset = 0u, slice_size = 0u;
    xb_macho_file_reader_status status;
    if (!wide_to_utf8(wide_path, path, (int)sizeof(path))) {
        ++state->errors;
        return;
    }
    if (state->macho_seen >= XB_SCAN_MAX_MACHO) {
        state->stopped = 1;
        return;
    }
    ++state->macho_seen;
    status = xb_macho_read_file_metadata_for_arch(cpu_type, path, deps,
        XB_DYLIB_METADATA_MAX_DEPENDENCIES, &dep_count,
        rpaths, XB_DYLIB_METADATA_MAX_RPATHS, &rpath_count,
        &slice_offset, &slice_size);
    if (!state->first_item) putchar(',');
    state->first_item = 0;
    fputs("{\"path\":", stdout);
    json_string(path);
    fputs(",\"status\":", stdout);
    json_string(xb_macho_file_reader_status_name(status));
    if (status == XB_MACHO_FILE_READER_OK) {
        printf(",\"architecture\":\"%s\",\"slice_offset\":%llu,"
               "\"slice_size\":%llu,\"dependency_count\":%llu,"
               "\"runpath_count\":%llu,\"dependencies\":[",
               cpu_type == XB_MACHO_CPU_TYPE_ARM64 ? "arm64" : "x86_64",
               (unsigned long long)slice_offset,
               (unsigned long long)slice_size,
               (unsigned long long)dep_count,
               (unsigned long long)rpath_count);
        for (i = 0u; i < dep_count; ++i) {
            if (i != 0u) putchar(',');
            fputs("{\"command\":", stdout);
            switch (deps[i].command) {
            case XB_MACHO_LC_LOAD_DYLIB: json_string("LC_LOAD_DYLIB"); break;
            case XB_MACHO_LC_ID_DYLIB: json_string("LC_ID_DYLIB"); break;
            case XB_MACHO_LC_LOAD_WEAK_DYLIB: json_string("LC_LOAD_WEAK_DYLIB"); break;
            case XB_MACHO_LC_REEXPORT_DYLIB: json_string("LC_REEXPORT_DYLIB"); break;
            case XB_MACHO_LC_LAZY_LOAD_DYLIB: json_string("LC_LAZY_LOAD_DYLIB"); break;
            case XB_MACHO_LC_LOAD_UPWARD_DYLIB: json_string("LC_LOAD_UPWARD_DYLIB"); break;
            default: json_string("unknown"); break;
            }
            fputs(",\"install_name\":", stdout);
            json_string(deps[i].install_name);
            putchar('}');
        }
        fputs("],\"runpaths\":[", stdout);
        for (i = 0u; i < rpath_count; ++i) {
            if (i != 0u) putchar(',');
            json_string(rpaths[i]);
        }
        putchar(']');
    } else {
        ++state->errors;
    }
    putchar('}');
}

static void scan_directory(const wchar_t *directory, unsigned depth,
                           xb_scan_state *state, uint32_t cpu_type) {
    wchar_t *pattern;
    wchar_t *child;
    WIN32_FIND_DATAW entry;
    HANDLE find;
    size_t length;
    if (state->stopped) return;
    if (depth > XB_SCAN_MAX_DEPTH) { ++state->errors; return; }
    pattern = (wchar_t *)malloc(XB_SCAN_PATH_CAPACITY * sizeof(wchar_t));
    child = (wchar_t *)malloc(XB_SCAN_PATH_CAPACITY * sizeof(wchar_t));
    if (pattern == NULL || child == NULL) {
        free(pattern);
        free(child);
        ++state->errors;
        return;
    }
    length = wcslen(directory);
    if (length + 3u >= XB_SCAN_PATH_CAPACITY) {
        free(pattern);
        free(child);
        ++state->errors;
        return;
    }
    wcscpy_s(pattern, XB_SCAN_PATH_CAPACITY, directory);
    if (length != 0u && pattern[length - 1u] != L'\\' &&
        pattern[length - 1u] != L'/')
        wcscat_s(pattern, XB_SCAN_PATH_CAPACITY, L"\\");
    wcscat_s(pattern, XB_SCAN_PATH_CAPACITY, L"*");
    find = FindFirstFileW(pattern, &entry);
    if (find == INVALID_HANDLE_VALUE) {
        free(pattern);
        free(child);
        ++state->errors;
        return;
    }
    do {
        DWORD attrs = entry.dwFileAttributes;
        size_t dir_len;
        if (wcscmp(entry.cFileName, L".") == 0 ||
            wcscmp(entry.cFileName, L"..") == 0) continue;
        if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0u) continue;
        dir_len = wcslen(directory);
        if (dir_len + wcslen(entry.cFileName) + 3u >= XB_SCAN_PATH_CAPACITY) {
            ++state->errors;
            continue;
        }
        wcscpy_s(child, XB_SCAN_PATH_CAPACITY, directory);
        if (dir_len != 0u && child[dir_len - 1u] != L'\\' &&
            child[dir_len - 1u] != L'/')
            wcscat_s(child, XB_SCAN_PATH_CAPACITY, L"\\");
        wcscat_s(child, XB_SCAN_PATH_CAPACITY, entry.cFileName);
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
            scan_directory(child, depth + 1u, state, cpu_type);
        } else {
            ++state->files_seen;
            if (state->files_seen > XB_SCAN_MAX_FILES) {
                state->stopped = 1;
                break;
            }
            if (is_macho_candidate(child)) emit_macho(child, state, cpu_type);
            if (state->macho_seen >= XB_SCAN_MAX_MACHO) {
                state->stopped = 1;
                break;
            }
        }
    } while (!state->stopped && FindNextFileW(find, &entry));
    FindClose(find);
    free(pattern);
    free(child);
}

int wmain(int argc, wchar_t **argv) {
    DWORD attrs;
    xb_scan_state state;
    char root[XB_SCAN_PATH_CAPACITY];
    uint32_t cpu_type = XB_MACHO_CPU_TYPE_X86_64;
    int root_index = 1;
    if (argc == 4 && wcscmp(argv[1], L"--arch") == 0) {
        if (wcscmp(argv[2], L"arm64") == 0) cpu_type = XB_MACHO_CPU_TYPE_ARM64;
        else if (wcscmp(argv[2], L"x86_64") != 0) { fputs("Unsupported architecture\n", stderr); return 64; }
        root_index = 3;
    } else if (argc != 2) {
        fputs("Usage: macho_bundle_scan.exe [--arch x86_64|arm64] <Xcode.app directory>\n", stderr);
        return 64;
    }
    attrs = GetFileAttributesW(argv[root_index]);
    if (attrs == INVALID_FILE_ATTRIBUTES ||
        (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u ||
        (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0u) {
        fputs("{\"status\":\"invalid_root\"}\n", stdout);
        return 2;
    }
    memset(&state, 0, sizeof(state));
    state.first_item = 1;
    if (!wide_to_utf8(argv[root_index], root, (int)sizeof(root))) return 65;
    fputs("{\"schema_version\":1,\"status\":\"ok\",\"root\":", stdout);
    json_string(root);
    printf(",\"architecture_scope\":\"%s\",\"images\":[",
           cpu_type == XB_MACHO_CPU_TYPE_ARM64 ? "arm64" : "x86_64");
    scan_directory(argv[root_index], 0u, &state, cpu_type);
    printf("],\"files_scanned\":%llu,\"macho_candidates\":%llu,",
           (unsigned long long)state.files_seen,
           (unsigned long long)state.macho_seen);
    printf("\"inspection_errors\":%llu,\"truncated\":%s}\n",
           (unsigned long long)state.errors, state.stopped ? "true" : "false");
    return state.errors == 0u && !state.stopped ? 0 : 1;
}
