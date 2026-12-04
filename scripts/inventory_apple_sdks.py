#!/usr/bin/env python3
"""Read-only, bounded inventory of explicitly configured or conventional Apple SDK roots."""

from __future__ import annotations

import argparse
import json
import os
import platform
from pathlib import Path
from typing import Iterable

MAX_SDK_CHILDREN = 50
FRAMEWORKS = (
    "Foundation",
    "CoreFoundation",
    "CoreGraphics",
    "AppKit",
    "UIKit",
    "SwiftUI",
    "Metal",
    "QuartzCore",
)


def _unique(paths: Iterable[Path]) -> list[Path]:
    found: dict[str, Path] = {}
    for path in paths:
        text = str(path).strip()
        if text:
            candidate = Path(text).expanduser()
            found.setdefault(str(candidate).casefold(), candidate)
    return sorted(found.values(), key=lambda item: str(item).casefold())


def _sdk_search_roots(env: dict[str, str], system: str) -> list[Path]:
    roots: list[Path] = []
    sdkroot = env.get("SDKROOT")
    if sdkroot:
        roots.append(Path(sdkroot))

    developer_dir = env.get("DEVELOPER_DIR")
    if developer_dir:
        developer = Path(developer_dir)
        roots.extend((
            developer / "Platforms" / "MacOSX.platform" / "Developer" / "SDKs",
            developer / "SDKs",
        ))

    if system == "Darwin":
        roots.extend((
            Path("/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs"),
            Path("/Library/Developer/CommandLineTools/SDKs"),
        ))
    elif system == "Linux":
        roots.extend((
            Path("/opt/SDKs"),
            Path("/opt/AppleSDKs"),
            Path("/usr/local/share/SDKs"),
        ))
    return _unique(roots)


def _sdk_candidates(roots: list[Path]) -> tuple[list[Path], list[dict]]:
    candidates: list[Path] = []
    root_observations: list[dict] = []
    for root in roots:
        exists = root.exists()
        is_dir = root.is_dir()
        root_observations.append({
            "path": str(root),
            "exists": exists,
            "is_directory": is_dir,
        })
        if not exists:
            continue
        if root.is_dir() and root.name.casefold().endswith(".sdk"):
            candidates.append(root)
        elif root.is_dir():
            try:
                children = sorted(
                    (item for item in root.iterdir() if item.is_dir() and item.name.casefold().endswith(".sdk")),
                    key=lambda item: item.name.casefold(),
                )[:MAX_SDK_CHILDREN]
            except OSError:
                children = []
            candidates.extend(children)
    return _unique(candidates), root_observations


def _inspect_sdk(path: Path) -> dict:
    def exists(relative: str) -> bool:
        try:
            return (path / relative).exists()
        except OSError:
            return False

    settings = exists("SDKSettings.plist")
    headers = exists("usr/include")
    libraries = exists("usr/lib")
    system_frameworks = exists("System/Library/Frameworks")
    foundation_headers = exists("System/Library/Frameworks/Foundation.framework/Headers")
    frameworks = [
        name for name in FRAMEWORKS
        if exists(f"System/Library/Frameworks/{name}.framework")
    ]
    framework_header_counts = {
        name: exists(f"System/Library/Frameworks/{name}.framework/Headers")
        for name in ("Foundation", "CoreFoundation", "CoreGraphics", "AppKit", "UIKit", "SwiftUI", "Metal", "QuartzCore")
        if name in frameworks
    }
    return {
        "path": str(path),
        "sdk_settings_plist": settings,
        "usr_include": headers,
        "usr_lib": libraries,
        "system_frameworks_directory": system_frameworks,
        "foundation_headers": foundation_headers,
        "frameworks_found": frameworks,
        "framework_headers_present": framework_header_counts,
        "looks_like_macos_sdk": settings and headers and libraries and system_frameworks,
    }


def inventory_apple_sdks(
    env: dict[str, str] | None = None,
    system: str | None = None,
) -> dict:
    current_env = dict(os.environ if env is None else env)
    current_system = system or platform.system()
    roots = _sdk_search_roots(current_env, current_system)
    candidates, root_observations = _sdk_candidates(roots)
    sdk_reports = [_inspect_sdk(path) for path in candidates]
    complete_candidates = [item for item in sdk_reports if item["looks_like_macos_sdk"]]
    return {
        "schema_version": 1,
        "host": {
            "system": current_system,
            "release": platform.release(),
            "machine": platform.machine(),
        },
        "environment_hints": {
            key: current_env[key]
            for key in ("SDKROOT", "DEVELOPER_DIR")
            if current_env.get(key)
        },
        "search_roots": root_observations,
        "sdk_candidates": sdk_reports,
        "apple_macos_sdk_candidate_count": len(complete_candidates),
        "status": "macos_sdk_candidate_found" if complete_candidates else "no_macos_sdk_candidate_found",
        "read_only": True,
        "scan_limits": {
            "max_sdk_children_per_root": MAX_SDK_CHILDREN,
            "recursive_scan": False,
            "download_or_install": False,
        },
        "limitations": [
            "A directory matching these structural markers is only an SDK candidate; compatibility, provenance, licensing, and completeness are not verified.",
            "Framework directory presence does not prove usable headers, linkable binaries, ABI compatibility, or runtime behavior.",
            "This bounded scan does not search the entire filesystem and may miss SDKs outside configured or conventional roots.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="Write the JSON observation to this path")
    args = parser.parse_args()
    report = inventory_apple_sdks()
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
