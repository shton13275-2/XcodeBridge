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
        for line in image["dependencies"]:
            match = re.match(r"^\s*(.+?)\s+\(compatibility version ", line)
            if not match:
                continue
            dependency = match[1]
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
                rows[dependency] = {"dependency": dependency, "status": status, "consumers": []}
            if image["path"] not in rows[dependency]["consumers"]:
                rows[dependency]["consumers"].append(image["path"])
    ordered = sorted(rows.values(), key=lambda row: (-len(row["consumers"]), row["dependency"]))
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
