"""Compare metadata from Xcode and a local Darling installation, without loading code."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re


def compare(inventory, root):
    root = Path(root).resolve(strict=True)
    rows = {}
    for image in inventory["images"]:
        if "load_commands" in image:
            entries = [(x["path"], x["kind"]) for x in image["load_commands"]
                       if x["kind"] != "LC_RPATH"]
        else:
            entries = [(m[1], "unknown") for line in image["dependencies"]
                       if (m := re.match(r"^\s*(.+?)\s+\(compatibility version ", line))]
        for dependency, kind in entries:
            if dependency not in rows:
                status = "requires_loader_context"
                if dependency.startswith(("/System/", "/usr/lib/", "/Library/")):
                    path = root / dependency.lstrip("/")
                    try:
                        resolved = path.resolve(strict=True)
                        status = ("runtime_file_present" if resolved.is_relative_to(root)
                                  and resolved.is_file() else "runtime_path_unverified")
                    except (OSError, RuntimeError):
                        status = "runtime_path_not_found"
                elif dependency.startswith("/"):
                    status = "other_absolute_path"
                rows[dependency] = {"dependency": dependency, "status": status, "consumers": [], "load_kinds": {}, "entry_load_kinds": []}
            kinds = rows[dependency]["load_kinds"].setdefault(kind, [])
            if image["path"] not in kinds:
                kinds.append(image["path"])
            if image["path"] == inventory.get("entry") and kind not in rows[dependency]["entry_load_kinds"]:
                rows[dependency]["entry_load_kinds"].append(kind)
            if image["path"] not in rows[dependency]["consumers"]:
                rows[dependency]["consumers"].append(image["path"])
    ordered = sorted(rows.values(), key=lambda row: (-len(row["consumers"]), row["dependency"]))
    strong = {"LC_LOAD_DYLIB", "LC_REEXPORT_DYLIB", "LC_LOAD_UPWARD_DYLIB"}
    for row in ordered:
        row["strong_consumer_count"] = len({p for k, paths in row["load_kinds"].items()
                                            if k in strong for p in paths})
    missing = [row for row in ordered if row["status"] == "runtime_path_not_found"]
    print("Missing paths with strong loads:", sum(row["strong_consumer_count"] > 0 for row in missing))
    print("Missing direct strong entry loads:", [row["dependency"] for row in missing
          if strong.intersection(row["entry_load_kinds"])])
    return {"xcode_version": inventory["xcode_version"], "runtime_verified": False,
            "counts": dict(Counter(row["status"] for row in ordered)),
            "dependencies": ordered, "source_errors": inventory.get("errors", [])}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inventory", type=Path)
    parser.add_argument("--darling-root", type=Path, default=Path("/opt/darling/libexec/darling"))
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = compare(json.loads(args.inventory.read_text()), args.darling_root)
    args.output.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report["counts"]))


if __name__ == "__main__":
    main()
