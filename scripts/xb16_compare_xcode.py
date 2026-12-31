"""Compare metadata from Xcode and a local Darling installation, without loading code."""
import argparse
from collections import Counter, deque
import posixpath
import json
from pathlib import Path
import re
import sys
import subprocess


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


def provider_aliases(path):
    name = posixpath.basename(path)
    aliases = {name}
    if name.endswith(".dylib"):
        stem = name[:-6]
        aliases.add(stem)
        # nm can print libSystem rather than libSystem.B.dylib.
        aliases.add(stem.split(".")[0])
    return aliases


def inspect_provider_native(path):
    # Reuse the project's metadata-only parser; never dlopen the provider.
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
    try:
        from xcodebridge.macho import parse_file
        parsed = parse_file(path)
    finally:
        sys.path.pop(0)
    candidates = [s.image for s in parsed.slices if s.image.cpu_type == 0x01000007]
    if len(candidates) != 1 or candidates[0].file_type_name != "MH_DYLIB":
        raise ValueError("no unique x86_64 dylib slice")
    image = candidates[0]
    exports, reexports = set(), set()
    for command in image.commands:
        records = [*command.details.get("exports", []),
                   *command.details.get("streams", {}).get("export", {}).get("symbols", [])]
        for record in records:
            (reexports if record.get("reexport") else exports).add(record["name"])
    defined = {s.name for s in image.symbols
               if s.symbol_type & 0xe0 == 0 and s.symbol_type & 0x11 == 1
               and s.symbol_type & 0x0e in (0x02, 0x0e)}
    return exports, reexports, defined


def inspect_provider(path):
    try:
        return inspect_provider_native(path)
    except ValueError as error:
        try:
            output = subprocess.check_output(
                ["llvm-nm", "--arch=x86_64", "--defined-only", "--extern-only",
                 "--just-symbol-name", str(path)], text=True, timeout=60)
        except (OSError, subprocess.SubprocessError) as fallback:
            raise ValueError(f"{error}; LLVM fallback failed: {fallback}") from fallback
        print("Provider symbol-table fallback:", path, str(error))
        return set(), set(), {line.strip() for line in output.splitlines()
                              if line.strip() and not line.endswith(":")}


def reexport_evidence(root, dependency, symbol, inspect, cache):
    pending, visited = [dependency], set()
    while pending and len(visited) < 128:
        name = pending.pop(0)
        if name in visited or not name.startswith(("/usr/lib/", "/System/Library/")):
            continue
        visited.add(name)
        try:
            path = (root / name.lstrip("/")).resolve(strict=True)
            if not path.is_relative_to(root) or not path.is_file():
                continue
            if name != dependency:
                if name not in cache:
                    cache[name] = inspect(path)
                data = cache[name]
                if not isinstance(data, str) and any(symbol in group for group in data):
                    return name
            key = ("reexports", name)
            if key not in cache:
                from xcodebridge.macho import parse_file
                parsed = parse_file(path)
                cache[key] = [cmd.details["path"] for sl in parsed.slices
                              if sl.image.cpu_type == 0x01000007
                              for cmd in sl.image.commands
                              if cmd.name == "LC_REEXPORT_DYLIB"]
                print("Reexport dependencies:", name, cache[key])
            pending.extend(cache[key])
        except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
            print("Reexport inspection failed:", name, str(error))
            continue
    return None


def compare_entry_symbols(inventory, rows, root, inspect=inspect_provider):
    source = inventory.get("entry_imports", {"status": "not_collected"})
    entry_rows = [row for row in rows.values() if row["entry_load_kinds"]]
    findings, cache = [], {}
    for item in source.get("imports", []):
        matches = [row for row in entry_rows
                   if item["provider"] in provider_aliases(row["dependency"])]
        result = dict(item)
        if len(matches) != 1:
            result["status"] = "provider_unmapped" if not matches else "provider_ambiguous"
        else:
            row = matches[0]
            dependency = row["dependency"]
            result["dependency"] = dependency
            if row["status"] != "runtime_file_present":
                result["status"] = "provider_unverified"
            else:
                if dependency not in cache:
                    try:
                        cache[dependency] = inspect(root / dependency.lstrip("/"))
                    except (OSError, ValueError, RuntimeError) as error:
                        cache[dependency] = str(error)
                data = cache[dependency]
                if isinstance(data, str):
                    result.update(status="provider_inspection_failed", error=data)
                else:
                    exports, reexports, defined = data
                    symbol = item["symbol"]
                    result["status"] = ("direct_export_observed" if symbol in exports else
                                        "reexport_observed" if symbol in reexports else
                                        "external_definition_observed" if symbol in defined else
                                        "not_observed_in_provider")
        if result["status"] == "not_observed_in_provider" and result.get("dependency") == "/usr/lib/libSystem.B.dylib":
            provider = reexport_evidence(root, result["dependency"], item["symbol"], inspect, cache)
            if provider:
                result.update(status="reexport_chain_definition_observed", reexport_provider=provider)
        findings.append(result)
    for row in findings:
        print("Entry symbol:", row["symbol"], row.get("dependency", row.get("provider")), row["status"], row.get("error", ""))
    counts = dict(Counter(row["status"] for row in findings))
    print("Entry symbol evidence:", source["status"], counts,
          "unparsed:", source.get("unparsed_lines"))
    return {"source_status": source["status"], "unparsed_lines": source.get("unparsed_lines"),
            "counts": counts, "findings": findings, "runtime_verified": False}


def compare_accelerate_symbols(inventory, rows, root, inspect=inspect_provider):
    """Static evidence only; reexports and dlopen are evaluated separately."""
    source = inventory.get("accelerate_imports", {"status": "not_collected"})
    cache, findings = {}, []
    for item in source.get("findings", []):
        dependency, symbol = item["dependency"], item["symbol"]
        result = dict(item)
        if rows.get(dependency, {}).get("status") != "runtime_file_present":
            result["status"] = "provider_unverified"
        else:
            if dependency not in cache:
                try:
                    cache[dependency] = inspect(root / dependency.lstrip("/"))
                except (OSError, ValueError, RuntimeError) as error:
                    cache[dependency] = str(error)
            data = cache[dependency]
            if isinstance(data, str):
                result.update(status="provider_inspection_failed", error=data)
            else:
                exports, reexports, defined = data
                result["status"] = ("direct_export_observed" if symbol in exports else
                                    "reexport_observed" if symbol in reexports else
                                    "external_definition_observed" if symbol in defined else
                                    "not_observed_in_provider")
        findings.append(result)
    counts = dict(Counter(row["status"] for row in findings))
    print("Accelerate static evidence:", source["status"], counts)
    return {**source, "findings": findings, "counts": counts, "runtime_verified": False}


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
    if __package__:
        from .xb17_batch_symbols import compare as compare_batch
    else:
        from xb17_batch_symbols import compare as compare_batch

    def reexports(path):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
        try:
            from xcodebridge.macho import parse_file
        finally:
            sys.path.pop(0)
        return [cmd.details["path"] for sl in parse_file(path).slices
                if sl.image.cpu_type == 0x01000007 for cmd in sl.image.commands
                if cmd.name == "LC_REEXPORT_DYLIB"]

    batch = compare_batch(inventory.get("batch_imports", {"status": "not_collected"}),
                          rows, root, inspect_provider, reexports)
    print("XB17 batch static evidence:", batch["counts"])
    return {"batch_symbols": batch, "accelerate_symbols": compare_accelerate_symbols(inventory, rows, root),
            "entry_symbols": compare_entry_symbols(inventory, rows, root), "entry_trace": trace, "xcode_version": inventory["xcode_version"], "runtime_verified": False,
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


