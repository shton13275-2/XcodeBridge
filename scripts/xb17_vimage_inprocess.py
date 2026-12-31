"""Native x86_64 entry observations without a debugger or unknown calls.

Read a bounded executable-memory span inside our own lookup helper, decode
it with the system disassembler in a temporary directory, and retain only
aggregate register/operand observations. A symbol end is not established.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile

from xb17_vimage_native import summarize

NAMES = ("control", "vImageDecodeVectorHalf", "vImageEncodeVectorHalf")
BYTE_LIMIT = 96
HELPER = r'''
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) long xb17_control(const long *p, long n) {
    return *p + n;
}
static void record(const char *name, const void *ptr, int control) {
    if (!ptr) { printf("%s\tlookup_failed\n", name); return; }
    Dl_info sym;
    if (!control && (!dladdr(ptr, &sym) || sym.dli_saddr != ptr ||
        !sym.dli_sname || (strcmp(sym.dli_sname, name) &&
        (sym.dli_sname[0] != '_' || strcmp(sym.dli_sname + 1, name))))) {
        printf("%s\tentry_identity_unavailable\n", name); return;
    }
    mach_vm_address_t address = (mach_vm_address_t)(uintptr_t)ptr, base = address;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    kern_return_t rc = mach_vm_region(mach_task_self(), &base, &size,
        VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &count, &object);
    if (object != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), object);
    if (rc != KERN_SUCCESS || base > address || address - base >= size ||
        !(info.protection & VM_PROT_READ) || !(info.protection & VM_PROT_EXECUTE)) {
        printf("%s\tentry_region_unreadable\n", name); return;
    }
    mach_vm_size_t remaining = size - (address - base);
    size_t cap = remaining < 96 ? (size_t)remaining : 96;
    unsigned char bytes[96];
    mach_vm_size_t copied = 0;
    rc = mach_vm_read_overwrite(mach_task_self(), address, cap,
        (mach_vm_address_t)(uintptr_t)bytes, &copied);
    if (rc != KERN_SUCCESS || copied != cap) {
        printf("%s\tentry_read_failed\n", name); return;
    }
    printf("%s\tobserved\t", name);
    for (size_t i = 0; i < cap; ++i) printf("%02x", (unsigned)bytes[i]);
    putchar('\n');
}
int main(void) {
#if !defined(__x86_64__)
    return 2;
#endif
    void *h = dlopen("/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate",
                     RTLD_NOW | RTLD_LOCAL);
    if (!h) return 1;
    record("control", (const void *)&xb17_control, 1);
    record("vImageDecodeVectorHalf", dlsym(h, "vImageDecodeVectorHalf"), 0);
    record("vImageEncodeVectorHalf", dlsym(h, "vImageEncodeVectorHalf"), 0);
    dlclose(h);
    return 0;
}
'''


def private_records(raw):
    """Validate private helper pipe output. Never publish these bytes."""
    values = {}
    statuses = {"lookup_failed", "entry_identity_unavailable",
                "entry_region_unreadable", "entry_read_failed"}
    for line in raw.splitlines():
        parts = line.split("\t")
        if len(parts) not in (2, 3) or parts[0] not in NAMES or parts[0] in values:
            raise ValueError("invalid helper output")
        name, status = parts[:2]
        if status == "observed" and len(parts) == 3:
            if not re.fullmatch(r"(?:[0-9a-f]{2}){1,96}", parts[2]):
                raise ValueError("invalid bounded entry bytes")
            values[name] = (status, bytes.fromhex(parts[2]))
        elif status in statuses and len(parts) == 2:
            values[name] = (status, b"")
        else:
            raise ValueError("invalid helper status")
    if set(values) != set(NAMES):
        raise ValueError("incomplete helper output")
    return values


def operand_summary(text):
    shapes = []
    for line in text.splitlines():
        m = re.match(r"^\s*[0-9a-fA-F]+\s+([a-zA-Z][a-zA-Z0-9.]*)\s*(.*)$", line)
        if m:
            shapes.append((m[1], m[2]))
    if not shapes:
        return {"status": "instructions_unavailable"}
    return {"status": "observed", **summarize(shapes),
            "symbol_end_known": False}


def run(args, timeout):
    return subprocess.run(args, capture_output=True, timeout=timeout)


def collect(output):
    result = {"architecture": "x86_64", "abi_verified": False,
              "private_functions_called": False, "status": "inconclusive",
              "symbols": {}, "entry_byte_limit": BYTE_LIMIT}
    try:
        with tempfile.TemporaryDirectory(prefix="xb17-vimage-entry-") as tmp:
            root = Path(tmp)
            c, exe = root / "helper.c", root / "helper"
            c.write_text(HELPER, encoding="utf-8")
            r = run(["/usr/bin/xcrun", "clang", "-arch", "x86_64", "-O1",
                     "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], 30)
            if r.returncode:
                result["reason"] = "helper_compile_failed"
            else:
                r = run(["/usr/bin/arch", "-x86_64", str(exe)], 20)
                if r.returncode:
                    result["reason"] = "helper_failed"
                else:
                    records = private_records(r.stdout.decode("ascii"))
                    for name, (status, data) in records.items():
                        if status != "observed":
                            result["symbols"][name] = {"status": status}
                            continue
                        asm, obj = root / "entry.s", root / "entry.o"
                        # Temporary bytes are never logged, committed or uploaded.
                        asm.write_text(".text\n.globl _xb17_entry\n_xb17_entry:\n.byte " +
                                       ",".join("0x%02x" % b for b in data) + "\n")
                        linked = run(["/usr/bin/xcrun", "clang", "-arch", "x86_64",
                                      "-c", str(asm), "-o", str(obj)], 15)
                        if linked.returncode:
                            result["symbols"][name] = {"status": "temporary_object_failed"}
                            continue
                        decoded = run(["/usr/bin/otool", "-arch", "x86_64", "-tvV", str(obj)], 15)
                        result["symbols"][name] = (operand_summary(decoded.stdout.decode("utf-8", "replace"))
                                                  if decoded.returncode == 0
                                                  else {"status": "disassembler_failed"})
                    if all(v["status"] == "observed" for v in result["symbols"].values()):
                        result["status"] = "observed"
                    else:
                        result["reason"] = "incomplete_symbol_observations"
    except (OSError, UnicodeError, ValueError, subprocess.TimeoutExpired) as error:
        result["reason"] = type(error).__name__
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=Path, required=True)
    collect(p.parse_args().output)


if __name__ == "__main__":
    main()
