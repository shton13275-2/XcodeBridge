"""Collect metadata only from the runner's selected Xcode installation."""
import json
import re
import os
import plistlib
from pathlib import Path
import subprocess
import sys


def command(*args):
    return subprocess.check_output(args, text=True, timeout=60).strip()


def parse_entry_imports(output):
    imports, unparsed = [], 0
    for line in output.splitlines():
        if "(undefined)" not in line:
            continue
        match = re.search(r"\(undefined\)\s+(.*?)\bexternal\s+(\S+)(?:\s+\(from (.+?)\))?\s*$", line)
        if not match:
            unparsed += 1
            continue
        imports.append({"symbol": match[2], "provider": match[3],
                        "weak": "weak" in match[1].split()})
    return {"status": "collected", "imports": imports, "unparsed_lines": unparsed}


def accelerate_imports(bundle, images):
    """Collect imports for images directly linked to Accelerate or its subframeworks."""
    if __package__:
        from .xb16_compare_xcode import provider_aliases
    else:
        from xb16_compare_xcode import provider_aliases
    findings, errors = {}, []
    inspected = 0
    unparsed = 0
    for image in images:
        if image.get("analysis_status") != "x86_64":
            continue
        paths = {c["path"] for c in image["load_commands"] if c["kind"] != "LC_RPATH"}
        providers = {p for p in paths if p.startswith("/System/Library/Frameworks/Accelerate.framework/")}
        if not providers:
            continue
        try:
            result = parse_entry_imports(command("nm", "-arch", "x86_64", "-m", "-u",
                                                 str(bundle / image["path"])))
        except (subprocess.SubprocessError, OSError) as error:
            errors.append({"path": image["path"], "error": str(error)})
            continue
        inspected += 1
        unparsed += result["unparsed_lines"]
        for item in result["imports"]:
            matches = {p for p in paths if item["provider"] in provider_aliases(p)}
            if not matches.intersection(providers):
                continue
            if len(matches) != 1:
                errors.append({"path": image["path"], "symbol": item["symbol"],
                               "error": "ambiguous provider abbreviation"})
                continue
            dependency = next(iter(matches))
            key = (dependency, item["symbol"])
            row = findings.setdefault(key, {"dependency": dependency, "symbol": item["symbol"],
                                            "weak": True, "consumers": []})
            row["weak"] = row["weak"] and item["weak"]
            if image["path"] not in row["consumers"]:
                row["consumers"].append(image["path"])
    return {"status": "partial" if errors or unparsed else "collected",
            "inspected_images": inspected, "unparsed_lines": unparsed,
            "errors": errors, "findings": list(findings.values())}


def main():
    developer = Path(os.environ.get("DEVELOPER_DIR") or command("xcode-select", "-p")).resolve()
    bundle = developer.parent.parent
    with (bundle / "Contents/Info.plist").open("rb") as stream:
        info = plistlib.load(stream)
    entry = bundle / "Contents/MacOS" / info["CFBundleExecutable"]
    if not entry.is_file():
        raise ValueError("selected Xcode executable missing")
    targets = [entry]
    for directory in ("Frameworks", "SharedFrameworks", "PrivateFrameworks", "SystemFrameworks"):
        root = bundle / "Contents" / directory
        for framework in sorted(root.rglob("*.framework")):
            binary = framework / framework.stem
            if binary.is_file() and binary.resolve().is_relative_to(bundle):
                targets.append(binary)
        for binary in sorted(root.rglob("*.dylib")):
            if binary.is_file() and binary.resolve().is_relative_to(bundle):
                targets.append(binary)
    targets = list(dict.fromkeys(targets))
    images = []
    errors = []
    for binary in targets:
        relative = str(binary.relative_to(bundle))
        try:
            architectures = command("lipo", "-archs", str(binary))
            if "x86_64" not in architectures.split():
                images.append({"path": relative, "real_path": str(binary.resolve().relative_to(bundle)), "architectures": architectures,
                               "load_commands": [], "dependencies": [],
                               "analysis_status": "no_x86_64_slice"})
                continue
            load_commands = command("otool", "-arch", "x86_64", "-l", str(binary))
            commands = []
            for block in re.split(r"(?m)^Load command \d+\s*$", load_commands):
                kind = re.search(r"(?m)^\s*cmd (LC_(?:LOAD_DYLIB|LOAD_WEAK_DYLIB|REEXPORT_DYLIB|LOAD_UPWARD_DYLIB|LAZY_LOAD_DYLIB|RPATH))\s*$", block)
                name = re.search(r"(?m)^\s*(?:name|path) (.+?) \(offset \d+\)\s*$", block)
                if kind and name:
                    commands.append({"kind": kind[1], "path": name[1]})
            images.append({"path": relative, "real_path": str(binary.resolve().relative_to(bundle)), "load_commands": commands,
                           "architectures": architectures, "analysis_status": "x86_64",
                           "dependencies": command("otool", "-arch", "x86_64", "-L", str(binary)).splitlines()[1:]})
        except (subprocess.SubprocessError, OSError) as error:
            errors.append({"path": relative, "error": str(error)})
    try:
        entry_imports = parse_entry_imports(command("nm", "-arch", "x86_64", "-m", "-u", str(entry)))
    except (subprocess.SubprocessError, OSError) as error:
        entry_imports = {"status": "inspection_failed", "error": str(error), "imports": []}
    print("Entry imports:", entry_imports["status"], len(entry_imports["imports"]))
    if __package__:
        from .xb17_batch_symbols import collect, ACCELERATE
        from .xb16_compare_xcode import provider_aliases
    else:
        from xb17_batch_symbols import collect, ACCELERATE
        from xb16_compare_xcode import provider_aliases
    batch = collect(bundle, images, lambda path: parse_entry_imports(
        command("nm", "-arch", "x86_64", "-m", "-u", str(path))), provider_aliases)
    if errors:
        batch["status"] = "partial"
    # Reuse the same census rather than running nm again for Accelerate.
    accel = {**batch, "findings": [r for r in batch["findings"]
             if r["dependency"].startswith(ACCELERATE.split("/Versions/")[0] + "/")]}
    accel.pop("unmapped")
    print("XB17 batch imports:", batch["status"], len(batch["findings"]),
          "unmapped:", len(batch["unmapped"]), "images:", batch["inspected_images"])
    if errors:
        accel["status"] = "partial"
    print("Accelerate imports:", accel["status"], len(accel["findings"]), "images:", accel["inspected_images"])
    report = {"entry_imports": entry_imports, "accelerate_imports": accel, "batch_imports": batch, "xcode_version": command("xcodebuild", "-version"),
              "bundle_identifier": info.get("CFBundleIdentifier"),
              "entry": str(entry.relative_to(bundle)), "images": images,
              "errors": errors, "runtime_verified": False,
              "coverage": "x86_64 slices of main executable, bundled frameworks and dylibs under Frameworks, SharedFrameworks, PrivateFrameworks and SystemFrameworks"}
    Path(sys.argv[1]).write_text(json.dumps(report, indent=2) + "\n")
    print("Xcode inventory:", report["xcode_version"], "images:", len(images), "errors:", len(errors))
    print("x86_64 images:", sum(x["analysis_status"] == "x86_64" for x in images))
    if not images or images[0]["path"] != report["entry"] or images[0]["analysis_status"] != "x86_64":
        raise SystemExit("main executable inspection failed")


if __name__ == "__main__":
    main()


