#ifndef XB9_OBJC_DISPATCH_H
#define XB9_OBJC_DISPATCH_H

#include <stddef.h>
#include <stdint.h>

#if defined(__clang__) || defined(__GNUC__)
#define XB9_OBJC_SYSV_ABI __attribute__((sysv_abi))
#define XB9_OBJC_WIN64_ABI __attribute__((ms_abi))
#else
#error This prototype requires explicit SysV and Microsoft x64 ABI attributes.
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct xb9_objc_selector_entry;
struct xb9_objc_selector_alias;

typedef uintptr_t xb9_objc_selector;
/* IMPs are guest-callable SysV functions. The exact method prototype remains
 * a property of each call site and is intentionally not encoded here. */
typedef void (XB9_OBJC_SYSV_ABI *xb9_objc_imp)(void);

typedef struct xb9_objc_class xb9_objc_class;

/* Read-only translation boundary for guest virtual memory. The callback
 * copies exactly size bytes into out_buffer and returns nonzero only when the
 * complete guest range is readable. It must never expose a guest pointer as a
 * directly dereferenceable host pointer. It is called on concurrent dispatch
 * paths and must be thread-safe and reentrant. */
typedef int (*xb9_objc_guest_memory_read_fn)(
    void *context,
    uint64_t guest_address,
    void *out_buffer,
    size_t size);

typedef struct xb9_objc_method {
    xb9_objc_selector selector;
    xb9_objc_imp implementation;
} xb9_objc_method;

struct xb9_objc_class {
    const char *name;
    const xb9_objc_class *superclass;
    const xb9_objc_method *methods;
    size_t method_count;
    /* Preferred guest VM address of this class_t from the owning Mach-O. */
    uint64_t guest_class_address;
    /* Host mapping address written by pointer rebases in mapped Mach-O data. */
    uintptr_t mapped_class_address;
    /* Host address produced by the Mach-O mapper after pointer rebasing. */
    uintptr_t mapped_class_address;
};

/* Guest object addresses are opaque tokens here. The prototype deliberately
 * avoids reading an object's private isa representation. */
typedef struct xb9_objc_object_class {
    uintptr_t guest_object;
    const xb9_objc_class *class_object;
} xb9_objc_object_class;

typedef struct xb9_objc_registry {
    const xb9_objc_class *const *classes;
    size_t class_count;
    const xb9_objc_object_class *objects;
    size_t object_count;
    /* When populated, incoming SEL addresses are normalized to pool-local IDs
     * for lookup and to canonical_host_address before entering the IMP. */
    const struct xb9_objc_selector_entry *selector_entries;
    size_t selector_entry_count;
    const struct xb9_objc_selector_alias *selector_aliases;
    size_t selector_alias_count;
    /* Optional checked reader used by production objc_msgSendSuper2. When
     * absent, only the legacy synthetic host-readable descriptor is accepted. */
    xb9_objc_guest_memory_read_fn read_guest_memory;
    void *guest_memory_context;
} xb9_objc_registry;

/* Host-side resolved form of objc_super used after the guest descriptor has
 * been copied through xb9_objc_guest_memory_read_fn and its Class address has
 * been matched to the registry. */
typedef struct xb9_objc_super {
    uintptr_t receiver;
    const xb9_objc_class *current_class;
} xb9_objc_super;

typedef enum xb9_objc_dispatch_kind {
    XB9_OBJC_DISPATCH_ORDINARY = 0,
    XB9_OBJC_DISPATCH_SUPER2 = 1
} xb9_objc_dispatch_kind;

typedef enum xb9_objc_dispatch_status {
    XB9_OBJC_DISPATCH_OK = 0,
    XB9_OBJC_DISPATCH_NIL_RECEIVER,
    XB9_OBJC_DISPATCH_INVALID_ARGUMENT,
    XB9_OBJC_DISPATCH_INVALID_REGISTRY,
    XB9_OBJC_DISPATCH_UNKNOWN_RECEIVER,
    XB9_OBJC_DISPATCH_METHOD_NOT_FOUND,
    XB9_OBJC_DISPATCH_SUPER_DESCRIPTOR_UNREADABLE,
    XB9_OBJC_DISPATCH_UNKNOWN_CLASS
} xb9_objc_dispatch_status;

typedef struct xb9_objc_dispatch_binding {
    const xb9_objc_registry *registry;
    xb9_objc_dispatch_kind kind;
} xb9_objc_dispatch_binding;

typedef struct xb9_objc_dispatch_thunk {
    void *entry_point;
    void *allocation_base;
    size_t allocation_size;
} xb9_objc_dispatch_thunk;

typedef enum xb9_objc_dispatch_thunk_status {
    XB9_OBJC_DISPATCH_THUNK_OK = 0,
    XB9_OBJC_DISPATCH_THUNK_INVALID_ARGUMENT,
    XB9_OBJC_DISPATCH_THUNK_UNSUPPORTED_PLATFORM,
    XB9_OBJC_DISPATCH_THUNK_ALLOCATION_FAILED,
    XB9_OBJC_DISPATCH_THUNK_PROTECTION_FAILED,
    XB9_OBJC_DISPATCH_THUNK_CACHE_FLUSH_FAILED,
    XB9_OBJC_DISPATCH_THUNK_RELEASE_FAILED
} xb9_objc_dispatch_thunk_status;

xb9_objc_dispatch_status xb9_objc_registry_validate(
    const xb9_objc_registry *registry);

xb9_objc_dispatch_status xb9_objc_runtime_resolve(
    const xb9_objc_registry *registry,
    uintptr_t receiver,
    xb9_objc_selector selector,
    xb9_objc_imp *out_implementation);

xb9_objc_dispatch_status xb9_objc_runtime_resolve_super2(
    const xb9_objc_registry *registry,
    const xb9_objc_super *super_record,
    xb9_objc_selector selector,
    xb9_objc_imp *out_implementation);

xb9_objc_dispatch_status xb9_objc_dispatch_binding_validate(
    const xb9_objc_dispatch_binding *binding);

/* Win64 helper called only by the assembly gateway. receiver_or_super is
 * RDI's original value and selector is RSI's original value. On success,
 * out_canonical_selector is restored into RSI before the IMP is entered. */
xb9_objc_imp XB9_OBJC_WIN64_ABI xb9_objc_dispatch_resolve_win64(
    const xb9_objc_dispatch_binding *binding,
    uintptr_t receiver_or_super,
    xb9_objc_selector selector,
    uint32_t *out_status,
    uintptr_t *out_guest_receiver,
    uintptr_t *out_canonical_selector);

/* SysV entry uses R10 for the immutable binding supplied by its W^X stub. */
uintptr_t XB9_OBJC_SYSV_ABI xb9_objc_dispatch_entry_gateway(void);

xb9_objc_dispatch_thunk_status xb9_objc_dispatch_thunk_create(
    const xb9_objc_dispatch_binding *binding,
    xb9_objc_dispatch_thunk *out_thunk);

xb9_objc_dispatch_thunk_status xb9_objc_dispatch_thunk_destroy(
    xb9_objc_dispatch_thunk *thunk);

#ifdef __cplusplus
}
#endif

#endif
