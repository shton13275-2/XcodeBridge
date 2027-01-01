"""Select the newest installed Xcode with a release-style version and build."""
import plistlib
from pathlib import Path
import re
import sys


def main():
    candidates = []
    for app in sorted(Path("/Applications").glob("Xcode*.app")):
        try:
            with (app / "Contents/Info.plist").open("rb") as stream:
                info = plistlib.load(stream)
            with (app / "Contents/version.plist").open("rb") as stream:
                version_info = plistlib.load(stream)
        except (OSError, plistlib.InvalidFileException):
            continue
        version = info.get("CFBundleShortVersionString", "")
        build = version_info.get("ProductBuildVersion", "")
        if not re.fullmatch(r"\d+(?:\.\d+)*", version):
            continue
        if re.search(r"beta|preview|(?:^|[_ -])rc(?:[\d._ -]|$)", app.stem, re.I):
            continue
        if not re.fullmatch(r"\d+[A-Z]\d+", build):
            continue
        developer = app / "Contents/Developer"
        if developer.is_dir():
            print(f"Candidate: {app.name} {version} ({build})", file=sys.stderr)
            candidates.append((tuple(map(int, version.split("."))), build, str(developer)))
    if not candidates:
        raise SystemExit("No release-style installed Xcode found")
    selected = max(candidates)
    print(f"Selected: {selected[2]} ({selected[1]})", file=sys.stderr)
    print(selected[2])


if __name__ == "__main__":
    main()
