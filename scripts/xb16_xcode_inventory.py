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


def main():
    developer = Path(os.environ.get("DEVELOPER_DIR") or command("xcode-select", "-p")).resolve()
    bundle = developer.parent.parent
    with (bundle / "Contents/Info.plist").open("rb") as stream:
        info = plistlib.load(stream)
    entry = bundle / "Contents/MacOS" / info["CFBundleExecutable"]
    if not entry.is_file():
        raise ValueError("selected Xcode executable missing")
    targets = [entry]
    for directory in ("Frameworks", "SharedFrameworks", "PrivateFrameworks"):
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
    report = {"entry_imports": entry_imports, "xcode_version": command("xcodebuild", "-version"),
              "bundle_identifier": info.get("CFBundleIdentifier"),
              "entry": str(entry.relative_to(bundle)), "images": images,
              "errors": errors, "runtime_verified": False,
              "coverage": "x86_64 slices of main executable, bundled frameworks and dylibs under Frameworks, SharedFrameworks and PrivateFrameworks"}
    Path(sys.argv[1]).write_text(json.dumps(report, indent=2) + "\n")
    print("Xcode inventory:", report["xcode_version"], "images:", len(images), "errors:", len(errors))
    print("x86_64 images:", sum(x["analysis_status"] == "x86_64" for x in images))
    if not images or images[0]["path"] != report["entry"] or images[0]["analysis_status"] != "x86_64":
        raise SystemExit("main executable inspection failed")


if __name__ == "__main__":
    main()

