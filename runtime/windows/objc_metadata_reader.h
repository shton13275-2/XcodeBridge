#ifndef XB9_OBJC_METADATA_READER_H
#define XB9_OBJC_METADATA_READER_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define XB9_OBJC_METADATA_NAME_CAPACITY 256u
#define XB9_OBJC_METADATA_MAX_CLASSES 256u
#define XB9_OBJC_METADATA_MAX_METHODS 8192u
typedef enum xb9_objc_metadata_status {
    XB9_OBJC_METADATA_OK = 0,
    XB9_OBJC_METADATA_INVALID_ARGUMENT,
    XB9_OBJC_METADATA_MALFORMED_IMAGE,
    XB9_OBJC_METADATA_UNSUPPORTED_FORMAT,
    XB9_OBJC_METADATA_CAPACITY_EXCEEDED
} xb9_objc_metadata_status;
/* VM addresses stay integers: they are never cast to host pointers or run. */
typedef struct xb9_objc_metadata_class {
    uint64_t class_vm_address;
    uint64_t superclass_vm_address;
    size_t first_method;
    size_t method_count;
    char name[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_metadata_class;
typedef struct xb9_objc_metadata_method {
    uint64_t implementation_vm_address;
    char selector[XB9_OBJC_METADATA_NAME_CAPACITY];
    char type_encoding[XB9_OBJC_METADATA_NAME_CAPACITY];
} xb9_objc_metadata_method;
/*
 * Inspect a bounded little-endian x86_64 MH_EXECUTE, MH_DYLIB, or MH_BUNDLE
 * slice. The caller can obtain it with xb_macho_read_file_slice_for_arch.
 * Supports __objc_classlist, class_t/class_ro_t and absolute or relative
 * method lists. Pointers are preferred guest VM addresses translated only
 * through file-backed LC_SEGMENT_64 ranges.
 *
 * Chained/fixup-encoded class pointers, method-list arrays, categories,
 * metaclasses, protocols and runtime-mutated class_rw_t data are not followed.
 * Such encodings fail closed as UNSUPPORTED_FORMAT.
 *
 * Results are staged and copied only after the entire image passes. Counts
 * are zeroed on failure; caller arrays remain unchanged.
 */
xb9_objc_metadata_status xb9_objc_metadata_inspect_macho(
    const uint8_t *slice_bytes, size_t slice_size,
    xb9_objc_metadata_class *classes, size_t class_capacity,
    size_t *class_count, xb9_objc_metadata_method *methods,
    size_t method_capacity, size_t *method_count);
const char *xb9_objc_metadata_status_name(xb9_objc_metadata_status status);
#ifdef __cplusplus
}
#endif
#endif
