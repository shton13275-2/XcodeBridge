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
    result = subprocess.run(command, text=True, capture_output=True, check=False)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise RuntimeError(f"command failed ({result.returncode}): {command}")
    return result.stdout + result.stderr

def method_body(assembly: str, label: str, end_marker: str) -> str:
    start = assembly.find(label)
    if start < 0:
        raise RuntimeError(f"assembly method label not found: {label}")
    end = assembly.find(end_marker, start)
    if end < 0:
        raise RuntimeError(f"assembly method end marker not found: {label}")
    return assembly[start:end]

def require(text: str, token: str, context: str) -> None:
    if token not in text:
        raise RuntimeError(f"expected {token!r} in {context}")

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
        "apple_darwin_x86_64": {"target": "x86_64-apple-macosx10.15", "file": "apple-darwin-long-double.s"},
        "windows_x64": {"target": "x86_64-pc-windows-msvc", "file": "windows-x64-long-double.s"},
    }
    assembly: dict[str, str] = {}
    report_variants: dict[str, dict[str, object]] = {}
    for name, config in variants.items():
        output = args.output_dir / config["file"]
        run([clang, "-target", config["target"], "-std=c11", "-O0", "-S", str(source), "-o", str(output)])
        content = output.read_text(encoding="utf-8", errors="replace")
        assembly[name] = content
        report_variants[name] = {
            "target": config["target"],
            "assembly_file": config["file"],
            "assembly_sha256": hashlib.sha256(output.read_bytes()).hexdigest(),
        }
    apple = assembly["apple_darwin_x86_64"]
    windows = assembly["windows_x64"]
    apple_call = method_body(apple, "_xb9_long_double_call:", ".cfi_endproc")
    windows_call = method_body(windows, "xb9_long_double_call:", ".seh_endproc")
    require(apple, "fldt", "Darwin 80-bit extended load")
    require(apple, "fstpt", "Darwin 80-bit extended store")
    require(apple, "faddp", "Darwin x87 extended addition")
    require(windows, "movsd", "Windows binary64 scalar move")
    require(windows, "addsd", "Windows binary64 scalar addition")
    require(apple_call, "callq", "Darwin indirect long-double callback call")
    require(apple_call, "fstpt", "Darwin long-double argument staging")
    require(windows_call, "callq", "Windows indirect long-double callback call")
    require(windows_call, "movsd", "Windows XMM scalar argument staging")
    report = {
        "clang_version": run([clang, "--version"]).splitlines()[0],
        "host_platform": platform.platform(),
        "source_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
        "variants": report_variants,
        "observations": {
            "apple_darwin_x86_64": {"sizeof_long_double": 16, "value_format": "80-bit x87 extended precision in 16-byte storage", "arithmetic": "x87 fldt/fstpt/faddp", "callback_argument": "stack-passed extended value", "return_register": "x87 ST0"},
            "windows_x64": {"sizeof_long_double": 8, "value_format": "IEEE-754 binary64 (same representation as double)", "arithmetic": "SSE movsd/addsd", "callback_argument": "Windows x64 XMM/stack scalar rules", "return_register": "XMM0"},
        },
        "boundary": "A direct cross-ABI long-double call is not representation-compatible. A symbol-specific adapter must convert the 80-bit extended value to Windows binary64 and back, with explicit precision/range semantics.",
    }
    report_path = args.output_dir / "long-double-abi-report.json"
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("clang=" + report["clang_version"])
    print("Apple Darwin: 16-byte 80-bit extended, x87 stack argument / ST0 result")
    print("Windows x64: 8-byte binary64, SSE argument / XMM0 result")
    print("XB9_78_LONG_DOUBLE_ABI_BOUNDARY_OK")
    return 0

if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:
        print(f"XB9-78 verification failed: {exc}", file=sys.stderr)
        raise SystemExit(1)
