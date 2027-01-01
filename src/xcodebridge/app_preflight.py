"""Inspect a locally supplied app bundle without executing it or following external links."""
import argparse
import json
import os
import plistlib
from pathlib import Path

from xcodebridge.dependencies import analyze_files
from xcodebridge.launch_inventory import summarize

MAGICS = {bytes.fromhex(x) for x in (
    "feedface", "cefaedfe", "feedfacf", "cffaedfe",
    "cafebabe", "bebafeca", "cafebabf", "bfbafeca")}


def preflight(bundle, *, entry_only=False):
    bundle = Path(bundle).resolve(strict=True)
    contents = (bundle / "Contents").resolve(strict=True)
    if not contents.is_relative_to(bundle):
        raise ValueError("Contents outside bundle")
    plist = (contents / "Info.plist").resolve(strict=True)
    if not plist.is_relative_to(bundle):
        raise ValueError("Info.plist outside bundle")
    with plist.open("rb") as stream:
        info = plistlib.load(stream)
    name = info.get("CFBundleExecutable")
    if not isinstance(name, str) or not name or Path(name).name != name or name in (".", ".."):
        raise ValueError("invalid CFBundleExecutable")
    entry = (contents / "MacOS" / name).resolve(strict=True)
    if not entry.is_relative_to(bundle) or not entry.is_file():
        raise ValueError("invalid executable path")
    binaries = {entry}
    skipped = []
    if not entry_only:
        for root, dirs, files in os.walk(contents, followlinks=False):
            dirs[:] = sorted(d for d in dirs if not (Path(root) / d).is_symlink())
            for filename in sorted(files):
                path = Path(root) / filename
                if path.is_symlink() or not path.is_file():
                    continue
                try:
                    with path.open("rb") as stream:
                        if stream.read(4) in MAGICS:
                            binaries.add(path.resolve())
                except OSError:
                    skipped.append(str(path.relative_to(bundle)))
    analysis = analyze_files([entry, *sorted(binaries - {entry})])
    report = summarize(analysis)
    entry_x86_64 = any(row["path"] == str(entry) and row["cpu_type"] == 0x01000007
                       and row["file_type"] == "MH_EXECUTE" for row in analysis["images"])
    return {"bundle_identifier": info.get("CFBundleIdentifier"),
            "bundle_version": info.get("CFBundleShortVersionString"),
            "entry": str(entry.relative_to(bundle)),
            "scope": "entry_only" if entry_only else "full_bundle",
            "entry_x86_64_executable": entry_x86_64,
            "binary_count": len(binaries), "unreadable_files": skipped,
            "inventory": report, "runtime_verified": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--entry-only", action="store_true")
    args = parser.parse_args()
    report = preflight(args.bundle, entry_only=args.entry_only)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(bool(report["inventory"]["parse_errors"]))


if __name__ == "__main__":
    raise SystemExit(main())
