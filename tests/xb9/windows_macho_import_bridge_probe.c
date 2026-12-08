#include "macho_import_bridge.h"

#include <stdio.h>
#include <string.h>

static int expect_status(
    xb_macho_import_bridge_status actual,
    xb_macho_import_bridge_status expected) {
    return actual == expected;
}

int main(void) {
    const xb_macho_import_bridge_entry valid_entries[] = {
        {
            "_double_function",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12345000)
        },
        {
            "_other_double_function",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12346000)
        },
        {
            "_seven_argument_function",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12347000)
        },
        {
            "_integer_double_integer_function",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12348000)
        },
        {
            "_descriptor_driven_function",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DESCRIPTOR_DRIVEN_SYSV_TO_WIN64,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12349000)
        }
    };
    const xb_macho_import_bridge_registry valid_registry = {
        valid_entries, 5u
    };
    const xb_macho_import_bridge_entry duplicate_entries[] = {
        {
            "_duplicate",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12345000)
        },
        {
            "_duplicate",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12346000)
        }
    };
    const xb_macho_import_bridge_entry bad_abi_entries[] = {
        {
            "_bad_abi",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12345000)
        }
    };
    const xb_macho_import_bridge_entry bad_signature_entries[] = {
        {
            "_bad_signature",
            (xb_macho_import_bridge_signature)99,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            UINT64_C(0x12345000)
        }
    };
    const xb_macho_import_bridge_entry null_address_entries[] = {
        {
            "_null_address",
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE,
            XB_MACHO_IMPORT_BRIDGE_ABI_SYSV_AMD64,
            XB_MACHO_IMPORT_BRIDGE_ABI_WINDOWS_X64,
            0u
        }
    };
    const xb_macho_import_bridge_registry duplicate_registry = {
        duplicate_entries, 2u
    };
    const xb_macho_import_bridge_registry bad_abi_registry = {
        bad_abi_entries, 1u
    };
    const xb_macho_import_bridge_registry bad_signature_registry = {
        bad_signature_entries, 1u
    };
    const xb_macho_import_bridge_registry null_address_registry = {
        null_address_entries, 1u
    };
    const xb_macho_import_bridge_registry oversized_registry = {
        valid_entries, XB_MACHO_IMPORT_BRIDGE_MAX_ENTRIES + 1u
    };
    uint64_t selected = 0u;
    xb_macho_import_bridge_signature signature =
        XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;

    if (!expect_status(
            xb_macho_validate_import_bridge_registry(&valid_registry),
            XB_MACHO_IMPORT_BRIDGE_OK))
        return 1;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &valid_registry, "_double_function",
                UINT64_C(0x40001000), &selected, &signature),
            XB_MACHO_IMPORT_BRIDGE_OK) ||
        selected != UINT64_C(0x12345000) ||
        signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE)
        return 2;

    selected = 0u;
    signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &valid_registry, "_seven_argument_function",
                UINT64_C(0x40001000), &selected, &signature),
            XB_MACHO_IMPORT_BRIDGE_OK) ||
        selected != UINT64_C(0x12347000) ||
        signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_SEPTENARY)
        return 11;

    selected = 0u;
    signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &valid_registry, "_integer_double_integer_function",
                UINT64_C(0x40001000), &selected, &signature),
            XB_MACHO_IMPORT_BRIDGE_OK) ||
        selected != UINT64_C(0x12348000) ||
        signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_POINTER_DOUBLE_POINTER)
        return 12;

    selected = 0u;
    signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &valid_registry, "_descriptor_driven_function",
                UINT64_C(0x40001000), &selected, &signature),
            XB_MACHO_IMPORT_BRIDGE_OK) ||
        selected != UINT64_C(0x12349000) ||
        signature !=
            XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DESCRIPTOR_DRIVEN_SYSV_TO_WIN64)
        return 13;

    /* Exact, case-sensitive matching: an unlisted symbol stays direct. */
    selected = 0u;
    signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &valid_registry, "_Double_Function",
                UINT64_C(0x40001000), &selected, &signature),
            XB_MACHO_IMPORT_BRIDGE_OK) ||
        selected != UINT64_C(0x40001000) ||
        signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_INVALID)
        return 3;

    /* Legacy NULL-registry mode preserves the resolved provider address. */
    selected = 0u;
    if (!expect_status(
            xb_macho_select_import_bridge(
                NULL, "_double_function", UINT64_C(0x40002000),
                &selected, NULL),
            XB_MACHO_IMPORT_BRIDGE_OK) ||
        selected != UINT64_C(0x40002000))
        return 4;

    selected = UINT64_C(0xDEADBEEF);
    signature = XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &duplicate_registry, "_duplicate",
                UINT64_C(0x40001000), &selected, &signature),
            XB_MACHO_IMPORT_BRIDGE_DUPLICATE_SYMBOL) ||
        selected != UINT64_C(0xDEADBEEF) ||
        signature != XB_MACHO_IMPORT_BRIDGE_SIGNATURE_DOUBLE_DOUBLE)
        return 5;
    if (!expect_status(
            xb_macho_validate_import_bridge_registry(&bad_abi_registry),
            XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_ABI))
        return 6;
    if (!expect_status(
            xb_macho_validate_import_bridge_registry(&bad_signature_registry),
            XB_MACHO_IMPORT_BRIDGE_UNSUPPORTED_SIGNATURE))
        return 7;
    if (!expect_status(
            xb_macho_validate_import_bridge_registry(&null_address_registry),
            XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT))
        return 8;
    if (!expect_status(
            xb_macho_validate_import_bridge_registry(&oversized_registry),
            XB_MACHO_IMPORT_BRIDGE_TOO_MANY_ENTRIES))
        return 9;
    if (!expect_status(
            xb_macho_select_import_bridge(
                &valid_registry, "", UINT64_C(0x40001000), &selected, NULL),
            XB_MACHO_IMPORT_BRIDGE_INVALID_ARGUMENT))
        return 10;

    puts("XB9_81_IMPORT_BRIDGE_REGISTRY_OK");
    puts("XB9_106_DESCRIPTOR_DRIVEN_IMPORT_SIGNATURE_OK");
    return 0;
}
