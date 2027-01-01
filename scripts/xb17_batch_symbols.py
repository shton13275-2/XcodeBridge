"""XB17 metadata-only import census, cached provider comparison and lookup triage."""
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import json
import posixpath
import subprocess
import time

COREGRAPHICS = "/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"
LIBSYSTEM = "/usr/lib/libSystem.B.dylib"
ACCELERATE = "/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
BLOCKER = "_CGColorConversionInfoIterateFunctionsWithCallbacks"
PRIORITY = {(COREGRAPHICS, BLOCKER): 0, (LIBSYSTEM, "___tanpi"): 1,
            (ACCELERATE, "_dsyev$NEWLAPACK"): 2,
            (ACCELERATE, "_vImageDecodeVectorHalf"): 3,
            (ACCELERATE, "_vImageEncodeVectorHalf"): 4,
            (LIBSYSTEM, "__simd_cos_f4"): 5, (LIBSYSTEM, "__simd_sin_f4"): 6,
            (LIBSYSTEM, "__simd_pow_f4"): 7}
PRESENT = {"direct_export_observed", "reexport_observed",
           "external_definition_observed", "reexport_chain_definition_observed"}


def system_path(path):
    return (path.startswith(("/System/Library/", "/usr/lib/", "/Library/"))
            and posixpath.normpath(path) == path)


def collect(bundle, images, inspect, aliases):
    """Inspect each unique real image once. Preserve unmapped and weak imports."""
    targets = [i for i in images if i.get("analysis_status") == "x86_64"]
    unique = {i.get("real_path", i["path"]): i for i in targets}

    def read(pair):
        real, image = pair
        try:
            return real, inspect(bundle / image["path"]), None
        except (OSError, subprocess.SubprocessError, ValueError) as exc:
            return real, None, str(exc)

    findings, unmapped, errors = {}, {}, []
    unparsed = 0
    with ThreadPoolExecutor(max_workers=4) as pool:
        results = {real: (result, error) for real, result, error in pool.map(read, unique.items())}
    for image in targets:
        path = image["path"]
        result, error = results[image.get("real_path", path)]
        if error is not None:
            errors.append({"path": path, "error": error})
            continue
        unparsed += result["unparsed_lines"]
        paths = {c["path"] for c in image["load_commands"] if c["kind"] != "LC_RPATH"}
        by_alias = defaultdict(set)
        for dep in paths:
            for name in aliases(dep):
                by_alias[name].add(dep)
        for item in result["imports"]:
            matches = by_alias.get(item["provider"], set())
            if len(matches) != 1:
                status = "provider_ambiguous" if matches else "provider_unmapped"
                key = (item["symbol"], item["provider"], tuple(sorted(matches)))
                row = unmapped.setdefault(key, dict(item, status=status,
                                                     candidates=sorted(matches), consumers=[]))
            else:
                dep = next(iter(matches))
                key = (dep, item["symbol"])
                row = findings.setdefault(key, {"dependency": dep, "symbol": item["symbol"],
                                                "weak": True, "consumers": []})
            row["weak"] = row["weak"] and item["weak"]
            if path not in row["consumers"]:
                row["consumers"].append(path)
    return {"status": "partial" if errors or unparsed or unmapped else "collected",
            "inspected_images": len(targets) - len(errors), "unique_images": len(unique),
            "unparsed_lines": unparsed, "errors": errors,
            "unmapped": list(unmapped.values()), "findings": list(findings.values())}


def compare(source, rows, root, inspect, reexports):
    """Cache each provider and each reexport closure, not each symbol lookup."""
    root = Path(root).resolve()
    cache, closures = {}, {}

    def get(dep):
        if dep not in cache:
            try:
                path = (root / dep.lstrip("/")).resolve(strict=True)
                if not path.is_relative_to(root) or not path.is_file():
                    raise ValueError("provider outside runtime root or not a file")
                cache[dep] = (inspect(path), None, None)
                try:
                    cache[dep] = (cache[dep][0], reexports(path), None)
                except (OSError, ValueError, RuntimeError, subprocess.SubprocessError):
                    pass
            except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
                cache[dep] = (None, None, str(exc))
        return cache[dep]

    def closure(dep):
        if dep not in closures:
            pending, seen, covered = [dep], set(), {}
            complete = True
            while pending:
                name = pending.pop()
                if name in seen:
                    continue
                if len(seen) >= 256 or not system_path(name):
                    complete = False
                    continue
                seen.add(name)
                data, children, _ = get(name)
                if data is None or children is None:
                    complete = False
                if name != dep and data is not None:
                    for symbol in set().union(*data):
                        covered.setdefault(symbol, name)
                pending.extend(sorted(children or [], reverse=True))
            closures[dep] = covered, complete
        return closures[dep]

    findings = []
    for item in source.get("findings", []):
        dep, sym = item["dependency"], item["symbol"]
        row = dict(item)
        if not system_path(dep):
            row["status"] = "requires_loader_context"
        elif rows.get(dep, {}).get("status") != "runtime_file_present":
            row["status"] = "provider_unverified"
        else:
            data, _, error = get(dep)
            if data is None:
                row.update(status="provider_inspection_failed", error=error)
            elif sym in data[0]:
                row["status"] = "direct_export_observed"
            elif sym in data[1]:
                row["status"] = "reexport_observed"
            elif sym in data[2]:
                row["status"] = "external_definition_observed"
            else:
                covered, complete = closure(dep)
                row["status"] = ("reexport_chain_definition_observed" if sym in covered else
                                 "not_observed_in_provider" if complete else "reexport_coverage_incomplete")
                if sym in covered:
                    row["reexport_provider"] = covered[sym]
        findings.append(row)
    return {**source, "findings": findings, "counts": dict(Counter(r["status"] for r in findings)),
            "runtime_verified": False}


def summarize(findings):
    """Group actual missing lookups separately from failed provider opens."""
    by_provider = defaultdict(Counter)
    for row in findings:
        status = row["runtime_status"]
        counts = by_provider[row["dependency"]]
        counts[status] += 1
        if status == "unresolved":
            counts["weak_unresolved" if row["weak"] else "strong_unresolved"] += 1
            if any("/SceneKit.framework/" in c or "/VFX.framework/" in c
                   for c in row["consumers"]):
                counts["scenekit_or_vfx_unresolved"] += 1
    return {dep: dict(counts) for dep, counts in sorted(by_provider.items())}


def startup_triage(findings, comparison=None):
    """Rank evidence, not hypothetical GUI requirements. Never call symbols."""
    genres = {"CoreGraphics": "graphics", "AppKit": "gui", "QuartzCore": "graphics",
              "Metal": "gpu", "Vision": "vision", "CoreText": "text",
              "Accelerate": "numerics", "Foundation": "foundation",
              "CoreFoundation": "foundation", "SceneKit": "graphics", "VFX": "graphics"}
    comparison = comparison or {}
    trace = comparison.get("entry_trace", {})
    visited = set(trace.get("visited", []))
    rows = []
    for row in findings:
        dep, sym = row["dependency"], row["symbol"]
        provider = posixpath.basename(dep)
        genre = genres.get(provider, "other")
        if provider.startswith(("libSystem", "libdyld")):
            genre = "loader_system"
        elif provider.startswith(("libswift", "libobjc")):
            genre = "language_runtime"
        if sym.startswith("_vImage") and provider == "Accelerate":
            genre = "image_processing"
        status = row["runtime_status"]
        historical = (dep, sym) == (COREGRAPHICS, BLOCKER)
        if status == "unresolved" and historical:
            priority, evidence = "P0_historical_blocker", "actual_loader_exit_134_run_52978005292"
        elif status == "unresolved" and not row["weak"]:
            priority, evidence = "candidate_strong", "strong_import_and_failed_lookup"
        elif status == "unresolved":
            priority, evidence = "candidate_weak", "weak_import_and_failed_lookup"
        elif status == "resolved":
            priority, evidence = "lookup_resolved", "availability_only"
        else:
            priority, evidence = "unknown", status
        consumers = sorted(set(row["consumers"]) & visited)
        scope = ("strong_entry_trace_consumer" if consumers else
                 "outside_observed_trace" if visited and row["consumers"] else "unknown")
        rows.append({"startup_scope": scope, "trace_consumers": consumers,
                     "static_status": row.get("status", "unknown"),
                     "dependency": dep, "symbol": sym, "genre": genre,
                     "priority": priority, "evidence": evidence,
                     "runtime_status": status, "weak": row["weak"],
                     "consumers": row["consumers"]})
    order = {"P0_historical_blocker": 0, "candidate_strong": 1,
             "candidate_weak": 2, "unknown": 3, "lookup_resolved": 4}
    rows.sort(key=lambda r: (order[r["priority"]], r["genre"], r["dependency"], r["symbol"]))
    groups = defaultdict(Counter)
    for row in rows:
        groups[row["genre"]][row["priority"]] += 1
    return {"schema": 1, "current_launch_verified": False,
            "trace_image_count": len(visited),
            "trace_unresolved_count": len(trace.get("unresolved", [])),
            "trace_missing_path_count": len(trace.get("missing_chains", {})),
            "by_scope": {scope: dict(Counter(r["priority"] for r in rows if r["startup_scope"] == scope))
                         for scope in sorted({r["startup_scope"] for r in rows})},
            "unknown_reasons": dict(Counter(r["runtime_status"] for r in rows if r["priority"] == "unknown")),
            "unknown_static_reasons": dict(Counter(r["static_status"] for r in rows if r["priority"] == "unknown")),
            "complete_startup_closure": False,
            "counts": dict(Counter(r["priority"] for r in rows)),
            "by_genre": {k: dict(v) for k, v in sorted(groups.items())},
            "findings": rows}


def lookup(comparison, binary, execute, classify, budget=256, seconds=90):
    """Bounded dlsym only; availability does not prove ABI or implementation."""
    source = comparison.get("batch_symbols", {})
    selected = {}
    for row in source.get("findings", []):
        dep, sym = row["dependency"], row["symbol"]
        if (dep, sym) in PRIORITY or (system_path(dep) and row["status"] not in PRESENT):
            selected[(dep, sym)] = row
    for dep, sym in PRIORITY:
        selected.setdefault((dep, sym), {"dependency": dep, "symbol": sym, "weak": False,
                                       "status": "prior_loader_or_probe_evidence", "consumers": []})
    groups, output = defaultdict(list), []
    ordered = sorted(selected.values(), key=lambda r: (PRIORITY.get((r["dependency"], r["symbol"]), 99),
                  r["weak"], -len(r["consumers"]), r["dependency"], r["symbol"]))
    for row in ordered:
        dep, sym = row["dependency"], row["symbol"]
        if (not system_path(dep) or not sym.startswith("_") or len(sym) < 2 or
                sym[1:].startswith("@") or len(sym) > 2048 or len(dep) > 2048 or any(ord(c) < 32 for c in dep + sym)):
            output.append(dict(row, runtime_status="not_tested"))
        else:
            groups[dep].append(row)
    # Round-robin by provider: a larger library cannot exhaust the whole budget.
    batches = [([dep, *(r["symbol"][1:] for r in rows[i:i+64])], rows[i:i+64], i)
               for dep, rows in groups.items() for i in range(0, len(rows), 64)]
    batches.sort(key=lambda x: (x[2], min(PRIORITY.get((r["dependency"], r["symbol"]), 99)
                                         for r in x[1]), all(r["weak"] for r in x[1]),
                                -max(len(r["consumers"]) for r in x[1])))
    deadline = time.monotonic() + seconds
    open_failed = set()
    for args, rows, _ in batches:
        if args[0] in open_failed:
            output.extend(dict(r, runtime_status="not_tested_provider_open_failed") for r in rows)
            continue
        remaining = deadline - time.monotonic()
        if budget <= 0 or remaining <= 0:
            output.extend(dict(r, runtime_status="not_tested_budget") for r in rows)
            continue
        budget -= 1
        classified = classify(rows, execute(binary, args, timeout=min(8, remaining)))
        output.extend(classified)
        if classified and all(r["runtime_status"] == "provider_open_failed" for r in classified):
            open_failed.add(args[0])
    return {"inventory_status": source.get("status", "not_collected"), "lookup_only": True,
            "abi_verified": False, "runtime_verified": False,
            "counts": dict(Counter(r["runtime_status"] for r in output)),
            "by_provider": summarize(output), "startup_triage": startup_triage(output, comparison),
            "findings": output}


def main():
    import tempfile
    from xb16_runtime_symbols import build, execute, classify
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("comparison", type=Path)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="xb17-batch-") as directory:
        result = lookup(json.loads(args.comparison.read_text()), build(Path(directory)), execute, classify)
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    print("XB17 batch runtime lookup:", result["counts"])
    print("XB17 startup triage:", result["startup_triage"]["counts"])
    for scope, counts in result["startup_triage"]["by_scope"].items():
        print("XB17 startup scope:", scope, counts)
    print("XB17 unknown reasons:", result["startup_triage"]["unknown_reasons"])
    print("XB17 unknown static reasons:", result["startup_triage"]["unknown_static_reasons"])
    for genre, counts in result["startup_triage"]["by_genre"].items():
        print("XB17 startup genre:", genre, counts)
    for dep, counts in result["by_provider"].items():
        if counts.get("unresolved") or counts.get("provider_open_failed"):
            print("XB17 provider:", dep, counts)
    for row in result["findings"]:
        if (row["dependency"], row["symbol"]) in PRIORITY:
            print(row["symbol"], row["runtime_status"])


if __name__ == "__main__":
    main()
