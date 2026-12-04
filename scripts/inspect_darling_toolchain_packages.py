#!/usr/bin/env python3
"""Read-only inventory of compiler, linker, and SDK payloads in Darling .deb archives."""

from __future__ import annotations

import argparse
import json
import re
import subprocess
from pathlib import Path
from typing import Callable

TOOL_NAMES = re.compile(
    r"^(clang(?:\+\+|-cpp|-[0-9.]+)?|cc1(?:plus)?|ld(?:64|\.lld)?|lld|"
    r"llvm-[A-Za-z0-9._+-]+|swift|swiftc|swift-driver|swift-frontend|xcrun|xcodebuild)$",
    re.IGNORECASE,
)
SDK_NAMES = re.compile(r"^(MacOSX|iPhoneOS|iPhoneSimulator|AppleTVOS|WatchOS).*\.sdk$", re.IGNORECASE)
SDK_SUPPORT_FILES = {
    "stdio.h", "stdlib.h", "Foundation.h", "CoreFoundation.h",
    "libSystem.dylib", "libc++.dylib", "libclang.dylib", "libLLVM.dylib",
}


def _run(runner: Callable, args: list[str]) -> str:
    result = runner(args, capture_output=True, text=True, check=True)
    return result.stdout or ""


def _listed_path(line: str) -> str | None:
    # dpkg-deb --contents prints metadata followed by the archive path.
    match = re.match(r"^\\S+\\s+\\S+\\s+\\S+\\s+\\d{4}-\\d{2}-\\d{2}(?:\\s+\\d{2}:\\d{2})?\\s+(.+)$", line)
    return match.group(1).strip() if match else None


def inspect_archive(archive_dir: Path, runner: Callable = subprocess.run) -> dict:
    packages = []
    archives = sorted(archive_dir.rglob("*.deb"))
    for archive in archives:
        metadata = _run(
            runner, ["dpkg-deb", "-f", str(archive), "Package", "Version", "Depends"]
        )
        values = {}
        for line in metadata.splitlines():
            if ":" in line:
                key, value = line.split(":", 1)
                values[key.strip().lower()] = value.strip()

        listing = _run(runner, ["dpkg-deb", "--contents", str(archive)])
        matches = []
        for line in listing.splitlines():
            path = _listed_path(line)
            if not path:
                continue
            name = Path(path.rstrip("/")).name
            if TOOL_NAMES.fullmatch(name) or SDK_NAMES.fullmatch(name) or name in SDK_SUPPORT_FILES:
                matches.append(path)

        packages.append({
            "name": values.get("package", archive.name),
            "version": values.get("version"),
            "depends": values.get("depends"),
            "candidate_entries": sorted(set(matches)),
            "candidate_entry_count": len(set(matches)),
        })

    return {
        "archive_directory": str(archive_dir),
        "archive_package_count": len(archives),
        "packages": packages,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args(argv)
    report = inspect_archive(args.archive_dir)
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
