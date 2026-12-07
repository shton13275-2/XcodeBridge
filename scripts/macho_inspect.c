#include "macho_file_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
static void json_string(const char *value) {
    const unsigned char *p = (const unsigned char *)value;
    putchar('"');
    while (*p != 0u) {
        unsigned char ch = *p++;
        if (ch == '"' || ch == '\\') { putchar('\\'); putchar((int)ch); }
        else if (ch >= 0x20u && ch <= 0x7Eu) putchar((int)ch);
        else printf("\\u%04x", (unsigned int)ch);
    }
    putchar('"');
}
static const char *command_name(uint32_t command) {
    switch (command) {
    case XB_MACHO_LC_LOAD_DYLIB: return "LC_LOAD_DYLIB";
    case XB_MACHO_LC_ID_DYLIB: return "LC_ID_DYLIB";
    case XB_MACHO_LC_LOAD_WEAK_DYLIB: return "LC_LOAD_WEAK_DYLIB";
    case XB_MACHO_LC_REEXPORT_DYLIB: return "LC_REEXPORT_DYLIB";
    case XB_MACHO_LC_LAZY_LOAD_DYLIB: return "LC_LAZY_LOAD_DYLIB";
    case XB_MACHO_LC_LOAD_UPWARD_DYLIB: return "LC_LOAD_UPWARD_DYLIB";
    default: return "LC_UNKNOWN_DYLIB";
    }
}
static const char *command_role(uint32_t command) {
    return command == XB_MACHO_LC_ID_DYLIB ? "image_identity" : "dependency";
}
static int inspect_path(const char *path) {
    xb_dylib_dependency dependencies[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
    char runpaths[XB_DYLIB_METADATA_MAX_RPATHS][XB_DYLIB_METADATA_NAME_CAPACITY];
    size_t dependency_count = 0u, runpath_count = 0u, i;
    uint64_t slice_offset = 0u, slice_size = 0u;
    xb_macho_file_reader_status status = xb_macho_read_file_metadata(
        path, dependencies, XB_DYLIB_METADATA_MAX_DEPENDENCIES,
        &dependency_count, runpaths, XB_DYLIB_METADATA_MAX_RPATHS,
        &runpath_count, &slice_offset, &slice_size);
    if (status != XB_MACHO_FILE_READER_OK) {
        fputs("{\"status\":", stdout); json_string(xb_macho_file_reader_status_name(status));
        fputs(",\"path\":", stdout); json_string(path); fputs("}\n", stdout);
        return 2;
    }
    fputs("{\"schema_version\":1,\"status\":\"ok\",\"architecture\":\"x86_64\",\"path\":", stdout);
    json_string(path);
    printf(",\"selected_slice\":{\"offset\":%llu,\"size\":%llu},",
           (unsigned long long)slice_offset, (unsigned long long)slice_size);
    fputs("\"dylib_commands\":[", stdout);
    for (i = 0u; i < dependency_count; ++i) {
        if (i != 0u) putchar(',');
        fputs("{\"command\":", stdout); json_string(command_name(dependencies[i].command));
        fputs(",\"role\":", stdout); json_string(command_role(dependencies[i].command));
        fputs(",\"install_name\":", stdout); json_string(dependencies[i].install_name);
        printf(",\"timestamp\":%u,\"current_version\":%u,\"compatibility_version\":%u}",
               dependencies[i].timestamp, dependencies[i].current_version,
               dependencies[i].compatibility_version);
    }
    fputs("],\"runpaths\":[", stdout);
    for (i = 0u; i < runpath_count; ++i) {
        if (i != 0u) putchar(',');
        json_string(runpaths[i]);
    }
    fputs("]}\n", stdout);
    return 0;
}
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    char *utf8_path; int required, result;
    if (argc != 2) { fputs("Usage: macho_inspect.exe <Mach-O file path>\n", stderr); return 64; }
    required = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[1], -1, NULL, 0, NULL, NULL);
    if (required <= 0) return 65;
    utf8_path = (char *)malloc((size_t)required);
    if (utf8_path == NULL) return 70;
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[1], -1, utf8_path, required, NULL, NULL) <= 0) {
        free(utf8_path); return 65;
    }
    result = inspect_path(utf8_path); free(utf8_path); return result;
}
#else
int main(int argc, char **argv) {
    if (argc != 2) { fputs("Usage: macho_inspect <Mach-O file path>\n", stderr); return 64; }
    return inspect_path(argv[1]);
}
#endif
