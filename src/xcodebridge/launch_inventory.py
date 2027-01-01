"""Classify explicit Mach-O dependency evidence without claiming dyld readiness."""
import argparse
import json
from collections import Counter
from pathlib import Path

from xcodebridge.dependencies import analyze_files
from xcodebridge.macho import parse_file
from xcodebridge.symbols import resolve_chained_import_bindings


def classify(edge):
    if edge["resolution"] in {"resolved_exact", "resolved_loader_path", "resolved_rpath"}:
        return "explicit_input_match"
    if edge["resolution"] == "system_dependency":
        return "system_runtime_unverified"
    if edge["dependency"].startswith(("@rpath/", "@loader_path/", "@executable_path/")):
        return "relative_dependency_unresolved"
    return "other_dependency_unresolved"


def summarize(report):
    rows = [{**edge, "category": classify(edge)} for edge in report["dependencies"]]
    return {"mode": "static_launch_inventory", "runtime_verified": False,
            "parse_errors": [f for f in report["files"] if f["status"] == "error"],
            "counts": dict(sorted(Counter(row["category"] for row in rows).items())),
            "dependencies": rows}


def chained_symbol_inventory(path, providers):
    """Report chained import metadata only; other bind formats are not covered."""
    parsed = parse_file(path)
    slices = []
    for index, entry in enumerate(parsed.slices):
        image = entry.image
        selected = {}
        for name, provider in providers.items():
            matches = [s.image for s in provider.slices
                       if image.matches_dependency_architecture(s.image)]
            if len(matches) == 1:
                selected[name] = matches[0]
        imports = resolve_chained_import_bindings(image, selected)
        slices.append({"slice_index": index, "import_count": len(imports),
                       "coverage": "chained_imports_only",
                       "counts": dict(sorted(Counter(i["status"] for i in imports).items())),
                       "imports": imports})
    return {"runtime_verified": False, "slices": slices}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binaries", nargs="+", type=Path)
    parser.add_argument("--chained-symbols", action="store_true")
    args = parser.parse_args()
    report = summarize(analyze_files(args.binaries))
    if args.chained_symbols and not report["parse_errors"]:
        providers = {}
        ambiguous = set()
        for path in args.binaries:
            parsed = parse_file(path)
            names = {c.details.get("path") for s in parsed.slices for c in s.image.commands
                     if c.name == "LC_ID_DYLIB" and c.details.get("path")}
            for name in names:
                if name in providers:
                    ambiguous.add(name)
                providers[name] = parsed
        for name in ambiguous:
            providers.pop(name, None)
        report["ambiguous_provider_names"] = sorted(ambiguous)
        report["chained_symbols"] = [{"path": str(path), **chained_symbol_inventory(path, providers)}
                                     for path in args.binaries]
    print(json.dumps(report, indent=2))
    return int(bool(report["parse_errors"]))


if __name__ == "__main__":
    raise SystemExit(main())
