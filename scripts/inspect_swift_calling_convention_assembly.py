"""Extract bounded C-entrypoint thunk evidence from Swift assembly outputs."""
from __future__ import annotations
import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any

FUNCTIONS = ("xb5_cc_integer_pair", "xb5_cc_mixed_fp", "xb5_cc_six_integer")
END_RE = re.compile(r"(?im)^\\s*(?:\\.seh_endproc|\\.cfi_endproc)\\s*$")
CALL_RE = re.compile(r"(?im)^\\s*(?:callq?|bl)\\s+(.+?)\\s*$")
REGISTER_RE = re.compile(
    r"(?i)(?<![A-Za-z0-9_])%?(?:r(?:ax|bx|cx|dx|si|di|bp|sp|8|9|1[0-5])|"
    r"e(?:ax|bx|cx|dx|si|di|bp|sp)|xmm\\d+)(?![A-Za-z0-9_])"
)

def extract_function(assembly: str, symbol: str) -> str:
    # Clang emits trailing comments on global function labels on both targets.
    label = re.compile(rf"(?im)^_?{re.escape(symbol)}:\\s*(?:[#;].*)?$")
    match = label.search(assembly)
    if not match:
        raise ValueError(f"assembly function label not found: {symbol}")
    end = END_RE.search(assembly, match.end())
    if not end:
        raise ValueError(f"assembly function terminator not found: {symbol}")
    return assembly[match.start():end.end()]

def inspect_assembly(path: Path, platform: str, target: str) -> dict[str, Any]:
    try:
        assembly = path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        raise ValueError(f"cannot read assembly {path}: {exc}") from exc
    functions: dict[str, Any] = {}
    for symbol in FUNCTIONS:
        body = extract_function(assembly, symbol)
        calls = [item.strip() for item in CALL_RE.findall(body)]
        registers = sorted({item.lower().lstrip("%") for item in REGISTER_RE.findall(body)})
        if not calls:
            raise ValueError(f"{platform} {symbol} thunk contains no call instruction")
        functions[symbol] = {
            "call_targets": calls,
            "register_mentions": registers,
            "assembly_excerpt": body,
        }
    return {
        "platform": platform,
        "target_triple": target,
        "assembly_file": path.name,
        "functions": functions,
    }

def build_report(windows_asm: Path, darwin_asm: Path, windows_target: str, darwin_target: str) -> dict[str, Any]:
    windows = inspect_assembly(windows_asm, "windows", windows_target)
    darwin = inspect_assembly(darwin_asm, "darwin", darwin_target)
    return {
        "schema_version": 1,
        "scope": "unoptimized assembly for three @_cdecl entrypoint thunks forwarding into native Swift functions",
        "platforms": {"windows": windows, "darwin": darwin},
        "findings": [
            "Each stable C entrypoint has a compiler-emitted function body and at least one call instruction.",
            "The captured thunk assembly includes the compiler-generated transition from a C-callable entrypoint into a native Swift function.",
            "Register mentions are observations from these exact compiler builds and probe signatures, not a complete calling-convention specification.",
            "The Swift compiler versions and target ABIs differ; assembly text is not expected to be identical.",
            "This probe does not establish general Swift ABI compatibility or Apple ABI implementation on Windows.",
        ],
        "verdict": "assembly_evidence_captured_no_abi_equivalence_claim",
    }

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windows-assembly", required=True, type=Path)
    parser.add_argument("--darwin-assembly", required=True, type=Path)
    parser.add_argument("--windows-target", required=True)
    parser.add_argument("--darwin-target", required=True)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        report = build_report(args.windows_assembly, args.darwin_assembly,
                              args.windows_target, args.darwin_target)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + chr(10), encoding="utf-8")
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(f"Swift calling-convention assembly report written: {args.output}")
    print("Both platform thunk sets were located and contain call instructions.")
    print("Verdict: assembly evidence captured; no ABI equivalence claim")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
