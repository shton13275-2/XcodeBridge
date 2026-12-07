#ifndef XCODEBRIDGE_MACHO_FILE_READER_H
#define XCODEBRIDGE_MACHO_FILE_READER_H
#include "macho_dylib_metadata.h"
#ifdef __cplusplus
extern "C" {
#endif
#define XB_MACHO_FILE_MAX_BYTES (512u * 1024u * 1024u)
#define XB_MACHO_FAT_MAX_ARCHITECTURES 64u
#define XB_MACHO_CPU_TYPE_X86_64 UINT32_C(0x01000007)
#define XB_MACHO_CPU_TYPE_ARM64 UINT32_C(0x0100000C)
typedef enum xb_macho_file_reader_status {
 XB_MACHO_FILE_READER_OK=0, XB_MACHO_FILE_READER_INVALID_ARGUMENT,
 XB_MACHO_FILE_READER_OPEN_FAILED, XB_MACHO_FILE_READER_NOT_REGULAR,
 XB_MACHO_FILE_READER_TOO_LARGE, XB_MACHO_FILE_READER_READ_FAILED,
 XB_MACHO_FILE_READER_MALFORMED_CONTAINER,
 XB_MACHO_FILE_READER_X86_64_SLICE_NOT_FOUND,
 XB_MACHO_FILE_READER_METADATA_FAILED, XB_MACHO_FILE_READER_CAPACITY_EXCEEDED,
 XB_MACHO_FILE_READER_ARM64_SLICE_NOT_FOUND
} xb_macho_file_reader_status;
/* Read-only inspection of a real thin or FAT/FAT64 Mach-O file. The legacy
 * entry point selects x86_64; the architecture-aware entry point selects x86_64 or arm64. No mapping, binding,
 * dependency loading, symbol resolution, or code execution occurs.
 * LC_ID_DYLIB and LC_LOAD_DYLIB command values are preserved in each record.
 * Outputs are committed only after complete validation. */
/*
 * Read and select a thin/FAT Mach-O architecture slice into a caller-owned
 * buffer. The returned slice is allocated by this module and must be released
 * with xb_macho_free_file_slice. Outputs are cleared on failure.
 */
xb_macho_file_reader_status xb_macho_read_file_slice_for_arch(
 uint32_t requested_cpu_type, const char *utf8_path,
 uint8_t **out_slice_bytes, size_t *out_slice_size);
void xb_macho_free_file_slice(uint8_t *slice_bytes);
xb_macho_file_reader_status xb_macho_read_file_metadata_for_arch(
 uint32_t requested_cpu_type,
 const char *utf8_path, xb_dylib_dependency *dependencies,
 size_t dependency_capacity, size_t *dependency_count,
 char (*runpaths)[XB_DYLIB_METADATA_NAME_CAPACITY], size_t runpath_capacity,
 size_t *runpath_count, uint64_t *selected_slice_offset,
 uint64_t *selected_slice_size);
xb_macho_file_reader_status xb_macho_read_file_metadata(
 const char *utf8_path, xb_dylib_dependency *dependencies,
 size_t dependency_capacity, size_t *dependency_count,
 char (*runpaths)[XB_DYLIB_METADATA_NAME_CAPACITY], size_t runpath_capacity,
 size_t *runpath_count, uint64_t *selected_slice_offset,
 uint64_t *selected_slice_size);
const char *xb_macho_file_reader_status_name(xb_macho_file_reader_status status);
#ifdef __cplusplus
}
#endif
#endif
