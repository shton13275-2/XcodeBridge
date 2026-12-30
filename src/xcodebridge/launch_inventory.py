"""Classify explicit Mach-O dependency evidence without claiming dyld readiness."""
import argparse
import json
from collections import Counter
from pathlib import Path

from xcodebridge.dependencies import analyze_files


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binaries", nargs="+", type=Path)
    args = parser.parse_args()
    report = summarize(analyze_files(args.binaries))
    print(json.dumps(report, indent=2))
    return int(bool(report["parse_errors"]))


if __name__ == "__main__":
    raise SystemExit(main())
