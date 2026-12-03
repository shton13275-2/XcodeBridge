"""Compare executed Swift ABI behavior probes from Windows and Darwin."""
from __future__ import annotations
import argparse
import json
import sys
from pathlib import Path
from typing import Any

def load_json(path: Path) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"cannot read JSON file {path}: {exc}") from exc
    if not isinstance(value, dict):
        raise ValueError(f"expected JSON object in {path}")
    return value

def read_optional(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8-sig").strip()
    except OSError:
        return "unknown"

def validate_probe(label: str, probe: dict[str, Any]) -> None:
    if probe.get("schema_version") != 1:
        raise ValueError(f"{label} probe has unsupported schema_version")
    checks = probe.get("checks")
    if not isinstance(checks, dict) or not checks:
        raise ValueError(f"{label} probe is missing checks")
    failed = sorted(key for key, value in checks.items() if value is not True)
    if failed:
        raise ValueError(f"{label} probe failed checks: {', '.join(failed)}")
    for key in ("pointer_width_bits", "layout", "results"):
        if key not in probe:
            raise ValueError(f"{label} probe is missing {key}")
    if not isinstance(probe["layout"], dict):
        raise ValueError(f"{label} probe layout must be an object")
    if not isinstance(probe["results"], dict):
        raise ValueError(f"{label} probe results must be an object")
    if not isinstance(probe["pointer_width_bits"], int):
        raise ValueError(f"{label} probe pointer_width_bits must be an integer")

def compare_layouts(windows: dict[str, Any], darwin: dict[str, Any]) -> dict[str, Any]:
    wlayout, dlayout = windows["layout"], darwin["layout"]
    result: dict[str, Any] = {}
    for type_name in sorted(set(wlayout) | set(dlayout)):
        wvalue, dvalue = wlayout.get(type_name), dlayout.get(type_name)
        if not isinstance(wvalue, dict) or not isinstance(dvalue, dict):
            result[type_name] = {"present_both": False, "equal": False}
            continue
        fields = sorted(set(wvalue) | set(dvalue))
        comparisons = {field: wvalue.get(field) == dvalue.get(field) for field in fields}
        result[type_name] = {
            "present_both": True,
            "equal": all(comparisons.values()),
            "windows": wvalue,
            "darwin": dvalue,
            "field_matches": comparisons,
        }
    return result

def build_report(windows_dir: Path, darwin_dir: Path) -> dict[str, Any]:
    windows = load_json(windows_dir / "swift-abi-behavior.json")
    darwin = load_json(darwin_dir / "swift-abi-behavior.json")
    validate_probe("Windows", windows)
    validate_probe("Darwin", darwin)
    wtarget = load_json(windows_dir / "swift-target-info.json")
    dtarget = load_json(darwin_dir / "swift-target-info.json")
    wt = wtarget.get("target", {})
    dt = dtarget.get("target", {})
    warch = wt.get("arch") if isinstance(wt, dict) else None
    darch = dt.get("arch") if isinstance(dt, dict) else None
    wcompiler = read_optional(windows_dir / "swift-compiler-version.txt")
    dcompiler = read_optional(darwin_dir / "swift-compiler-version.txt")
    wresults, dresults = windows["results"], darwin["results"]
    result_keys = sorted(set(wresults) | set(dresults))
    runtime_results = {
        key: {
            "windows": wresults.get(key),
            "darwin": dresults.get(key),
            "equal": wresults.get(key) == dresults.get(key),
        }
        for key in result_keys
    }
    layouts = compare_layouts(windows, darwin)
    same_arch = warch == darch
    same_pointer_width = windows["pointer_width_bits"] == darwin["pointer_width_bits"]
    return {
        "schema_version": 1,
        "comparison_scope": "executed Swift layout, scalar-call, and C-bridge behavior probes",
        "toolchains": {
            "windows": {"compiler_version": wcompiler, "architecture": warch,
                        "pointer_width_bits": windows["pointer_width_bits"]},
            "darwin": {"compiler_version": dcompiler, "architecture": darch,
                       "pointer_width_bits": darwin["pointer_width_bits"]},
            "compiler_versions_match": wcompiler == dcompiler,
            "architectures_match": same_arch,
            "pointer_widths_match": windows["pointer_width_bits"] == darwin["pointer_width_bits"],
        },
        "layout_comparison": {
            "comparable_architecture": same_arch and same_pointer_width,
            "types": layouts,
            "all_layout_fields_match": all(item["equal"] for item in layouts.values()),
        },
        "runtime_results": runtime_results,
        "all_runtime_results_match": all(item["equal"] for item in runtime_results.values()),
        "c_interop": {
            "windows_c_to_swift_result": windows["results"].get("c_to_swift"),
            "windows_swift_to_c_result": windows["results"].get("swift_to_c"),
            "darwin_c_to_swift_result": darwin["results"].get("c_to_swift"),
            "darwin_swift_to_c_result": darwin["results"].get("swift_to_c"),
            "both_platform_checks_passed": (
                windows["checks"].get("c_to_swift") is True
                and windows["checks"].get("swift_to_c") is True
                and darwin["checks"].get("c_to_swift") is True
                and darwin["checks"].get("swift_to_c") is True
            ),
        },
        "findings": [
            "Both platform probes executed and passed their in-process assertions.",
            "Compiler versions and platform ABIs are not controlled to be identical.",
            "Matching measured layouts and return values are evidence for these specific test types and calls only.",
            "The C bridge tests a small fixed-width integer call in each direction; it does not cover general C/Swift interoperability.",
            "This report does not establish Apple ABI compatibility, framework compatibility, or Xcode compatibility.",
        ],
        "verdict": "runtime_probe_passed_no_abi_equivalence_claim",
    }

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--windows", required=True, type=Path)
    parser.add_argument("--darwin", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        report = build_report(args.windows, args.darwin)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(f"Swift ABI behavior comparison written: {args.output}")
    print(f"Architectures match: {report['toolchains']['architectures_match']}")
    print(f"Layout fields match: {report['layout_comparison']['all_layout_fields_match']}")
    print(f"Runtime results match: {report['all_runtime_results_match']}")
    print("Verdict: runtime probes passed; no ABI equivalence claim")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
