"""Read-only native vImage ABI evidence from a debugger-owned lookup helper.

Never invoke these private functions. The report contains aggregate register
observations, not addresses, instructions, immediates, or native code.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

SYMBOLS = {
    "control": "xb17_control_address",
    "vImageDecodeVectorHalf": "xb17_decode_address",
    "vImageEncodeVectorHalf": "xb17_encode_address",
}
ARGS = {
    "rdi": ("rdi", "edi", "di", "dil"),
    "rsi": ("rsi", "esi", "si", "sil"),
    "rdx": ("rdx", "edx", "dx", "dl", "dh"),
    "rcx": ("rcx", "ecx", "cx", "cl", "ch"),
    "r8": ("r8", "r8d", "r8w", "r8b"),
    "r9": ("r9", "r9d", "r9w", "r9b"),
}
ALIASES = {a: r for r, aliases in ARGS.items() for a in aliases}
LIMIT = 48

HELPER = r'''
#include <dlfcn.h>
void *volatile xb17_control_address;
void *volatile xb17_decode_address;
void *volatile xb17_encode_address;

__attribute__((noinline)) long xb17_control(const long *p, long n) {
    return *p + n;
}
__attribute__((noinline)) void xb17_ready(void) {
    __asm__ volatile("" ::: "memory");
}
int main(void) {
    void *h = dlopen("/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate",
                     RTLD_NOW | RTLD_LOCAL);
    if (!h) return 1;
    xb17_control_address = (void *)&xb17_control;
    xb17_decode_address = dlsym(h, "vImageDecodeVectorHalf");
    xb17_encode_address = dlsym(h, "vImageEncodeVectorHalf");
    xb17_ready();
    dlclose(h);
    return 0;
}
'''


def summarize(instructions):
    """Aggregate AT&T operand evidence; mentions are not data-flow or types."""
    registers, memory, aliases, vector = Counter(), Counter(), Counter(), Counter()
    stack, count, control = 0, 0, "not_seen"
    for mnemonic, operands in instructions:
        if count >= LIMIT:
            break
        count += 1
        for reg in re.findall(r"%([a-z][a-z0-9]*)", operands.lower()):
            if reg in ALIASES:
                registers[ALIASES[reg]] += 1
                aliases[reg] += 1
            elif re.fullmatch(r"(?:xmm|ymm|zmm)[0-7]", reg):
                vector[reg] += 1
        for expr in re.findall(r"\(([^()]*)\)", operands.lower()):
            refs = set(re.findall(r"%([a-z][a-z0-9]*)", expr))
            for name in {ALIASES[r] for r in refs if r in ALIASES}:
                memory[name] += 1
            if refs.intersection(("rsp", "rbp", "esp", "ebp")):
                stack += 1
        # Don't report instruction names or decode unreachable linear bytes.
        op = mnemonic.lower()
        if op.startswith("ret"):
            control = "return"
            break
        if op in ("jmp", "jmpq", "ljmp"):
            control = "unconditional_transfer"
            break
        if op in ("call", "callq", "lcall"):
            # Later register mentions may describe a callee's arguments.
            control = "call"
            break
        if op.startswith("j") or op.startswith("loop"):
            control = "conditional_transfer"
            break
    return {
        "instruction_count": count,
        "argument_register_mentions": dict(registers),
        "argument_register_alias_mentions": dict(aliases),
        "argument_memory_operand_mentions": dict(memory),
        "vector_register_mentions": dict(vector),
        "stack_memory_operand_count": stack,
        "first_control_transfer": control,
    }


def read_symbol(target, variable):
    value = target.FindFirstGlobalVariable(variable)
    if not value.IsValid() or not value.GetError().Success():
        return {"status": "pointer_unavailable"}
    pointer = value.GetValueAsUnsigned(0)
    if not pointer:
        return {"status": "lookup_failed"}
    address = target.ResolveLoadAddress(pointer)
    if not address.IsValid():
        return {"status": "address_unavailable"}
    symbol = address.GetSymbol()
    if not symbol.IsValid():
        return {"status": "symbol_range_unavailable"}
    start = symbol.GetStartAddress().GetLoadAddress(target)
    end = symbol.GetEndAddress().GetLoadAddress(target)
    if start != pointer or not start < end < (1 << 64) - 1:
        return {"status": "symbol_range_unavailable"}
    items = target.ReadInstructions(address, min(LIMIT, end - start), "att")
    shapes = []
    for i in range(min(items.GetSize(), LIMIT)):
        ins = items.GetInstructionAtIndex(i)
        if not ins.IsValid():
            break
        pos = ins.GetAddress().GetLoadAddress(target)
        size = ins.GetByteSize()
        if not start <= pos < end or not 0 < size <= end - pos:
            break
        shapes.append((ins.GetMnemonic(target) or "", ins.GetOperands(target) or ""))
    if not shapes:
        return {"status": "instructions_unavailable"}
    return {"status": "observed", **summarize(shapes)}


def observe(debugger, output):
    """Called inside LLDB. Only inspect our own stopped helper process."""
    result = {"architecture": "unknown", "abi_verified": False,
              "private_functions_called": False, "status": "inconclusive", "symbols": {}}
    try:
        import lldb
        target = debugger.GetSelectedTarget()
        result["architecture"] = target.GetTriple().split("-")[0]
        process = target.GetProcess()
        if result["architecture"] != "x86_64" or process.GetState() != lldb.eStateStopped:
            result["reason"] = "wrong_architecture_or_process_not_stopped"
        elif not any(t.GetFrameAtIndex(0).GetFunctionName() == "xb17_ready"
                     for t in process if t.GetNumFrames()):
            result["reason"] = "lookup_helper_breakpoint_not_reached"
        else:
            result["symbols"] = {name: read_symbol(target, var) for name, var in SYMBOLS.items()}
            if all(r["status"] == "observed" for r in result["symbols"].values()):
                result["status"] = "observed"
            else:
                result["reason"] = "incomplete_symbol_observations"
    except Exception as error:
        result["reason"] = type(error).__name__
    Path(output).write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")


def collect(output):
    result = {"architecture": "x86_64", "abi_verified": False,
              "private_functions_called": False, "status": "inconclusive", "symbols": {}}
    with tempfile.TemporaryDirectory(prefix="xb17-vimage-") as tmp:
        root = Path(tmp)
        source, exe, report = root / "lookup.c", root / "lookup", root / "report.json"
        source.write_text(HELPER, encoding="utf-8")
        try:
            built = subprocess.run(
                ["/usr/bin/xcrun", "clang", "-arch", "x86_64", "-g", "-O0",
                 "-Wall", "-Wextra", "-Werror", str(source), "-o", str(exe)],
                capture_output=True, timeout=45)
            if built.returncode:
                result["reason"] = "helper_compile_failed"
                result["compile_exit"] = built.returncode
            else:
                # LLDB output may include native addresses: never forward it.
                command = [
                    "/usr/bin/xcrun", "lldb", "--batch", "--no-lldbinit",
                    "-o", "breakpoint set --name xb17_ready",
                    "-o", "run",
                    "-o", "command script import " + shlex.quote(str(Path(__file__).resolve())),
                    "-o", "script xb17_vimage_native.observe(lldb.debugger, " + repr(str(report)) + ")",
                    "--", str(exe)]
                debugged = subprocess.run(command, capture_output=True, timeout=75)
                if report.is_file():
                    result = json.loads(report.read_text(encoding="utf-8"))
                else:
                    result["reason"] = "lldb_no_report"
                result["lldb_exit"] = debugged.returncode
        except (OSError, ValueError, subprocess.TimeoutExpired) as error:
            result["reason"] = type(error).__name__
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=Path, required=True)
    collect(p.parse_args().output)


if __name__ == "__main__":
    main()
