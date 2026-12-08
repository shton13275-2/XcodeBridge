#ifndef XCODEBRIDGE_MACHO_IMPORT_BRIDGE_H
#define XCODEBRIDGE_MACHO_IMPORT_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES 128u
#define XB_MACHO_IMPORT_BRIDGE_SYMBOL_CAPACITY 256u

typedef enum xb_macho_import_bridge_abi {
    XB_MACHO_IMPORT_BRIDGE_ABI_INVALID = 0,
    XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64 = 1,
    XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64 = 2
} xb_macho_import_bridge_abi;

/* Signature identifiers describe the function type implemented by the
 * supplied bridge. They are explicit metadata; Mach-O bind records do not
 * carry C prototypes and cannot be used to infer a signature. */
typedef enum xb_macho_import_bridge_signature {
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID = 0,
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE = 1,
    /* Guest: SysV ext80 long double(long double). Host: Win64
     * binary64 double(double). */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_EXT80_UNARY_TO_BINARY64_UNARY = 2,
    /* Guest and host: uintptr_t(uintptr_t), with SysV RDI -> Win64 RCX. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_UNARY = 3,
    /* Guest and host: uintptr_t(uintptr_t, uintptr_t), RDI/RSI -> RCX/RDX. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_BINARY = 4,
    /* Four uintptr_t args: SysV RDI/RSI/RDX/RCX -> Win64 RCX/RDX/R8/R9. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_QUAD = 5,
    /* Seven uintptr_t args: six SysV registers + stack arg -> four Win64 registers + three stack args. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY = 6,
    /* uintptr_t(uintptr_t, double, uintptr_t): SysV RDI/XMM0/RSI -> Win64 RCX/XMM1/R8. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER = 7,
    /* uintptr_t({double, uintptr_t}): SysV XMM0+RDI -> Win64 indirect RCX. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE = 8,
    /* {double, uintptr_t} return: Win64 hidden RCX result -> SysV XMM0+RAX. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_RETURN = 9,
    /* {double, uintptr_t} -> same aggregate: SysV XMM0+RDI to Win64 RDX
     * indirect input plus RCX hidden return buffer, back to XMM0+RAX. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_MIXED_AGGREGATE_ROUNDTRIP = 10,
    /* Fixed signature supplied by an immutable XB9 SysV ABI descriptor. */
    XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DESCRIPTOR_DRIVEN_SYSV_TO_WIN64 = 11
} xb_macho_import_bridge_signature;

typedef enum xb_macho_import_bridge_status {
    XB_MACHO_IMPORT_BRIDGE_OK = 0,
    XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT,
    XB_MACHO_IMPORT_BRIDGE_INVALID_SYMBOL,
    XB_MACHO_IMPORT_BRIDGE_TOO_MANY_ENTRIES,
    XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_ABI,
    XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_SIGNATURE,
    XB_MACHO_IMPORT_BRIDGE_DUPLICATE_SYMBOL
} xb_macho_import_bridge_status;

typedef struct xb_macho_import_bridge_entry {
    const char *symbol_name;
    xb_macho_import_bridge_signature signature;
    xb_macho_import_bridge_abi guest_abi;
    xb_macho_import_bridge_abi host_abi;
    /* Address of a callable entry point using guest_abi. This must be a
     * real signature-correct thunk; a data-conversion helper is not enough. */
    uint64_t bridge_address;
} xb_macho_import_bridge_entry;

typedef struct xb_macho_import_bridge_registry {
    const xb_macho_import_bridge_entry *entries;
    size_t entry_count;
} xb_macho_import_bridge_registry;

/* A NULL registry is the legacy direct-binding policy. A non-NULL registry
 * is validated in full before any lookup or import pointer is published. */
xb_macho_import_bridge_status xb_macho_validate_import_bridge_registry(
    const xb_macho_import_bridge_registry *registry);

/* Select an exact, case-sensitive symbol override. If no entry matches,
 * out_address receives resolved_address unchanged. out_signature is optional
 * and receives INVALID for an unoverridden symbol. Outputs are unchanged on
 * failure. */
xb_macho_import_bridge_status xb_macho_select_import_bridge(
    const xb_macho_import_bridge_registry *registry,
    const char *symbol_name,
    uint64_t resolved_address,
    uint64_t *out_address,
    xb_macho_import_bridge_signature *out_signature);

const char *xb_macho_import_bridge_status_name(
    xb_macho_import_bridge_status status);

#ifdef __cplusplus
}
#endif

#endif
