"""Compare metadata from Xcode and a local Darling installation, without loading code."""
import argparse
from collections import Counter, deque
import posixpath
import json
from pathlib import Path
import re


STRONG = {"LC_LOAD_DYLIB", "LC_REEXPORT_DYLIB", "LC_LOAD_UPWARD_DYLIB"}


def trace_entry(inventory, rows):
    """Follow the first discovered strong chain per image in bundle coordinates."""
    images = {name: image for image in inventory["images"]
              for name in (image["path"], image.get("real_path", image["path"]))}
    entry = inventory.get("entry")
    pending = deque([(entry, (), [])]) if entry else deque()
    visited, missing, unresolved = set(), {}, []
    while pending:
        name, inherited, chain = pending.popleft()
        image = images.get(name)
        if not image or "load_commands" not in image or image.get("analysis_status") == "no_x86_64_slice":
            unresolved.append(chain + [name])
            continue
        if image["path"] in visited:
            continue
        visited.add(image["path"])
        chain = chain + [image["path"]]
        loader = image.get("real_path", name)

        def expand(path):
            for token, base in (("@loader_path", loader), ("@executable_path", entry)):
                if path == token or path.startswith(token + "/"):
                    return posixpath.normpath(posixpath.dirname(base) + path[len(token):])
            return path

        local = [expand(c["path"]) for c in image["load_commands"] if c["kind"] == "LC_RPATH"]
        roots = tuple(dict.fromkeys([*local, *inherited]))
        for cmd in image["load_commands"]:
            if cmd["kind"] not in STRONG:
                continue
            dep = cmd["path"]
            status = rows[dep]["status"]
            if status == "runtime_path_not_found":
                missing.setdefault(dep, chain + [dep])
            elif status != "runtime_file_present":
                candidates = ([posixpath.normpath(root + dep[6:]) for root in roots]
                              if dep.startswith("@rpath/") else [expand(dep)])
                match = next((p for p in candidates if p in images), None)
                if match:
                    pending.append((match, roots, chain))
                else:
                    unresolved.append(chain + [dep])
    return {"visited": sorted(visited), "missing_chains": missing, "unresolved": unresolved}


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
    for row in ordered:
        row["strong_consumer_count"] = len({p for k, paths in row["load_kinds"].items()
                                            if k in STRONG for p in paths})
    missing = [row for row in ordered if row["status"] == "runtime_path_not_found"]
    print("Missing paths with strong loads:", sum(row["strong_consumer_count"] > 0 for row in missing))
    print("Missing direct strong entry loads:", [row["dependency"] for row in missing
          if STRONG.intersection(row["entry_load_kinds"])])
    entry_image = next((i for i in inventory["images"] if i["path"] == inventory.get("entry")), {})
    entry_commands = entry_image.get("load_commands", [])
    print("Entry load command count:", len(entry_commands))
    for cmd in entry_commands:
        print("Entry command:", cmd["kind"], cmd["path"], rows.get(cmd["path"], {}).get("status", ""))
    trace = trace_entry(inventory, rows)
    print("Strong entry trace: images", len(trace["visited"]), "unresolved", len(trace["unresolved"]))
    for chain in trace["missing_chains"].values():
        print("Missing runtime path:", " -> ".join(chain))
    return {"entry_trace": trace, "xcode_version": inventory["xcode_version"], "runtime_verified": False,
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
