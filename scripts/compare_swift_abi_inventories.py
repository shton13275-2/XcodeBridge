"""Compare paired Windows and Darwin Swift ABI evidence without claiming compatibility."""
from __future__ import annotations
import argparse, json, re, sys
from pathlib import Path
from typing import Any

def load_json(path: Path) -> dict[str, Any]:
    try: value = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as exc: raise ValueError(f"cannot read JSON file {path}: {exc}") from exc
    if not isinstance(value, dict): raise ValueError(f"expected JSON object in {path}")
    return value

def read_text(path: Path) -> str:
    try: return path.read_text(encoding="utf-8-sig")
    except OSError as exc: raise ValueError(f"cannot read text file {path}: {exc}") from exc

def target_summary(info: dict[str, Any]) -> dict[str, Any]:
    target = info.get("target")
    if not isinstance(target, dict): raise ValueError("target info is missing target object")
    triple, arch = target.get("triple"), target.get("arch")
    if not isinstance(triple, str) or not isinstance(arch, str): raise ValueError("target info is missing target.triple or target.arch")
    match = re.search(r"apple-macosx([0-9]+(?:\.[0-9]+)*)", triple)
    return {"triple": triple, "architecture": arch, "platform": target.get("platform"),
            "deployment_target": match.group(1) if match else None,
            "pointer_width_bits": target.get("pointerWidthInBits")}

def parse_pe_imports(text: str) -> list[str]:
    return sorted({m.group(1).lower() for m in re.finditer(r"^\s+([A-Za-z0-9_.+-]+\.dll)\s*$", text, re.M | re.I)})

def parse_darwin_dependencies(text: str) -> list[str]:
    result = set()
    for line in text.splitlines():
        line = line.strip()
        if not line or line.endswith(":"): continue
        match = re.match(r"(/\S+)", line)
        if match:
            path = match.group(1)
            if ".framework/" in path:
                result.add((path.split(".framework/", 1)[0] + ".framework").rsplit("/", 1)[-1])
            elif path.endswith(".dylib"): result.add(path.rsplit("/", 1)[-1])
    return sorted(result)

def parse_symbols(text: str) -> list[str]:
    symbols = set()
    for line in text.splitlines():
        fields = line.strip().split()
        if len(fields) >= 3 and re.fullmatch(r"[0-9A-Fa-f]+", fields[0]) and len(fields[1]) == 1:
            symbols.add(fields[-1])
        elif len(fields) >= 4 and fields[0].isdigit() and fields[1].isdigit() and re.fullmatch(r"[0-9A-Fa-f]+", fields[2]):
            symbols.add(fields[3])
    return sorted(symbols)

def build_comparison(windows: Path, darwin: Path) -> dict[str, Any]:
    wi, di = load_json(windows / "swift-target-info.json"), load_json(darwin / "swift-target-info.json")
    wt, dt = target_summary(wi), target_summary(di)
    wc, dc = str(wi.get("compilerVersion", "unknown")), str(di.get("compilerVersion", "unknown"))
    wdeps = parse_pe_imports(read_text(windows / "swift-pe-dependencies.txt"))
    ddeps = parse_darwin_dependencies(read_text(darwin / "swift-darwin-dependencies.txt"))
    ws, ds = parse_symbols(read_text(windows / "swift-abi-exports.txt")), parse_symbols(read_text(darwin / "swift-abi-exports.txt"))
    cname = "xb5_abi_c_add_one"
    return {
      "schema_version": 1, "comparison_scope": "captured Swift ABI probe metadata and binary dependency/export inventories only",
      "toolchains": {"windows": {"compiler_version": wc, "target": wt, "object_format": "PE/COFF"},
        "darwin": {"compiler_version": dc, "target": dt, "object_format": "Mach-O"},
        "compiler_versions_match": wc == dc, "architectures_match": wt["architecture"] == dt["architecture"],
        "deployment_targets_match": wt["deployment_target"] == dt["deployment_target"], "object_formats_match": False},
      "dependencies": {"windows_pe_imports": wdeps, "darwin_linked_libraries": ddeps,
        "same_basename_intersection": sorted(set(wdeps) & set(ddeps))},
      "exports": {"windows_exports": ws, "darwin_global_symbols": ds, "c_abi_symbol": cname,
        "c_abi_symbol_present_windows": cname in {s.lstrip("_") for s in ws},
        "c_abi_symbol_present_darwin": cname in {s.lstrip("_") for s in ds},
        "exact_symbol_intersection": sorted(set(ws) & set(ds))},
      "findings": ["Windows and Darwin artifacts use different object formats (PE/COFF and Mach-O).",
        "Compiler versions differ; symbol differences cannot be attributed solely to the target platform.",
        "Matching exported names do not establish matching calling conventions, type layout, ownership, or runtime semantics.",
        "The probe is a narrow sample and does not establish Apple framework, dyld, AppKit, or Xcode compatibility."],
      "verdict": "evidence_only_no_abi_compatibility_claim"}

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windows", required=True, type=Path); parser.add_argument("--darwin", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path); args = parser.parse_args(argv)
    try:
        report = build_comparison(args.windows, args.darwin)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr); return 2
    print(f"Swift ABI evidence comparison written: {args.output}")
    print(f"Architectures match: {report['toolchains']['architectures_match']}")
    print(f"Compiler versions match: {report['toolchains']['compiler_versions_match']}")
    print("Verdict: evidence only; no ABI compatibility claim")
    return 0

if __name__ == "__main__": raise SystemExit(main())
