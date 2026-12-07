from __future__ import annotations
import argparse
import hashlib
import json
import platform
import shutil
import subprocess
import sys
from pathlib import Path

def run(command: list[str]) -> str:
    completed = subprocess.run(command, text=True, capture_output=True, check=False)
    if completed.returncode != 0:
        sys.stderr.write(completed.stdout)
        sys.stderr.write(completed.stderr)
        raise RuntimeError(f"command failed ({completed.returncode}): {' '.join(command)}")
    return completed.stdout + completed.stderr

def method_body(assembly: str, method_label: str) -> str:
    start = assembly.find(method_label)
    if start < 0:
        raise RuntimeError(f"method label not found: {method_label}")
    ends = [pos for token in (".seh_endproc", ".cfi_endproc")
            if (pos := assembly.find(token, start)) >= 0]
    if not ends:
        raise RuntimeError(f"method end marker not found: {method_label}")
    end = min(ends)
    return assembly[start:end + len(".seh_endproc")]

def require(body: str, token: str, context: str) -> None:
    if token not in body:
        raise RuntimeError(f"expected {token!r} in {context}")

def compile_variant(clang: str, source: Path, output: Path, target: str,
                    runtime: str, dispatch: str | None = None) -> str:
    command = [clang, "-target", target, f"-fobjc-runtime={runtime}",
               "-nostdinc", "-S", "-O0"]
    if dispatch is not None:
        command.extend(["-Xclang", f"-fobjc-dispatch-method={dispatch}"])
    command.extend([str(source), "-o", str(output)])
    run(command)
    if not output.exists() or output.stat().st_size == 0:
        raise RuntimeError(f"compiler did not produce assembly: {output}")
    return output.read_text(encoding="utf-8", errors="replace")

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--clang", default=shutil.which("clang") or "clang")
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    clang = shutil.which(args.clang) or args.clang
    if not Path(clang).exists() and shutil.which(clang) is None:
        raise RuntimeError(f"clang executable not found: {args.clang}")
    args.output_dir.mkdir(parents=True, exist_ok=True)
    source = args.source.resolve()
    variants = {
        "apple_darwin": {
            "target": "x86_64-apple-macosx10.15",
            "runtime": "macosx-10.15",
            "dispatch": None,
            "file": "apple-darwin.s",
        },
        "windows_gnustep_default": {
            "target": "x86_64-pc-windows-msvc",
            "runtime": "gnustep-2.0",
            "dispatch": None,
            "file": "windows-gnustep-default.s",
        },
        "windows_gnustep_lookup_sender": {
            "target": "x86_64-pc-windows-msvc",
            "runtime": "gnustep-2.0",
            "dispatch": "legacy",
            "file": "windows-gnustep-lookup-sender.s",
        },
    }
    records: dict[str, dict[str, object]] = {}
    assemblies: dict[str, str] = {}
    for name, config in variants.items():
        destination = args.output_dir / str(config["file"])
        assembly = compile_variant(
            clang, source, destination, str(config["target"]),
            str(config["runtime"]),
            config["dispatch"] if isinstance(config["dispatch"], str) else None)
        assemblies[name] = assembly
        records[name] = {
            "target": config["target"],
            "runtime": config["runtime"],
            "dispatch": config["dispatch"] or "compiler-default",
            "assembly_file": config["file"],
            "assembly_sha256": hashlib.sha256(destination.read_bytes()).hexdigest(),
        }
    apple_ordinary = method_body(assemblies["apple_darwin"],
                                 '"-[XB9DispatchChild ordinarySend:]"')
    apple_super = method_body(assemblies["apple_darwin"],
                              '"-[XB9DispatchChild superSend]"')
    win_default_ordinary = method_body(assemblies["windows_gnustep_default"],
                                       "_i_XB9DispatchChild__ordinarySend_")
    win_default_super = method_body(assemblies["windows_gnustep_default"],
                                    "_i_XB9DispatchChild__superSend")
    win_lookup_ordinary = method_body(assemblies["windows_gnustep_lookup_sender"],
                                      "_i_XB9DispatchChild__ordinarySend_")
    win_lookup_super = method_body(assemblies["windows_gnustep_lookup_sender"],
                                   "_i_XB9DispatchChild__superSend")
    require(apple_ordinary, "_objc_msgSend", "Apple ordinary send")
    require(apple_ordinary, "%rdi", "Apple ordinary-send receiver register")
    require(apple_ordinary, "%rsi", "Apple ordinary-send selector register")
    require(apple_super, "_objc_msgSendSuper2", "Apple super send")
    require(apple_super, "%rdi", "Apple super-send argument register")
    require(apple_super, "%rsi", "Apple super-send selector register")
    require(win_default_ordinary, "objc_msgSend", "Windows default ordinary send")
    require(win_default_ordinary, "%rcx", "Windows default receiver register")
    require(win_default_ordinary, "%rdx", "Windows default selector register")
    require(win_default_super, "objc_msg_lookup_super", "Windows default super send")
    require(win_default_super, "%rcx", "Windows default super argument register")
    require(win_default_super, "%rdx", "Windows default super selector register")
    require(win_lookup_ordinary, "objc_msg_lookup_sender",
            "Windows lookup-sender ordinary send")
    require(win_lookup_ordinary, "%rcx", "Windows lookup receiver register")
    require(win_lookup_ordinary, "%rdx", "Windows lookup selector register")
    require(win_lookup_ordinary, "%r8", "Windows lookup sender register")
    require(win_lookup_super, "objc_msg_lookup_super",
            "Windows lookup-sender super send")
    report = {
        "clang_version": run([clang, "--version"]).splitlines()[0],
        "host_platform": platform.platform(),
        "sdk_headers_used": False,
        "source_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
        "variants": records,
        "observations": {
            "apple_darwin": {
                "ordinary_send": "objc_msgSend",
                "super_send": "objc_msgSendSuper2",
                "receiver_selector_registers": ["rdi", "rsi"],
                "calling_convention": "Darwin x86_64 / System V AMD64",
            },
            "windows_gnustep_default": {
                "ordinary_send": "objc_msgSend",
                "super_send": "objc_msg_lookup_super, followed by indirect IMP call",
                "receiver_selector_registers": ["rcx", "rdx"],
                "calling_convention": "Microsoft x64",
            },
            "windows_gnustep_lookup_sender": {
                "ordinary_send": "objc_msg_lookup_sender, followed by indirect IMP call",
                "super_send": "objc_msg_lookup_super, followed by indirect IMP call",
                "lookup_receiver_selector_sender_registers": ["rcx", "rdx", "r8"],
                "calling_convention": "Microsoft x64",
                "dispatch_override": "-Xclang -fobjc-dispatch-method=legacy",
                "note": "The Objective-C runtime remains gnustep-2.0; legacy selects only the lookup-based dispatch code-generation path.",
            },
        },
        "boundary": (
            "Compiler-codegen evidence only. This does not test an Apple runtime, "
            "link or execute a Mach-O binary, or establish full Objective-C runtime compatibility."
        ),
    }
    report_path = args.output_dir / "objc-message-dispatch-abi-report.json"
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"clang={report['clang_version']}")
    for name, observation in report["observations"].items():
        registers = observation.get(
            "receiver_selector_registers",
            observation.get("lookup_receiver_selector_sender_registers"))
        print(f"{name}: ordinary={observation.get('ordinary_send')} "
              f"super={observation.get('super_send')} registers={registers}")
    print("XB9_73_OBJC_MESSAGE_DISPATCH_ABI_OK")
    return 0

if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(f"XB9-73 verification failed: {exc}", file=sys.stderr)
        raise SystemExit(1)
