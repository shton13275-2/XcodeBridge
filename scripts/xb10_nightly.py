"""Download a pinned official Darling nightly, verify both archives before installation."""
import argparse
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

BASE = "https://objectstorage.eu-frankfurt-1.oraclecloud.com/n/frkl6trjljgg/b/darlinghq/o"
KINDS = ("macho", "host-x86_64")


def load_lock(path):
    lock = json.loads(Path(path).read_text(encoding="utf-8"))
    if not re.fullmatch(r"[0-9]{8}", lock["date"]) or not re.fullmatch(r"[a-f0-9]{10}", lock["commit"]):
        raise ValueError("invalid nightly date or commit")
    if set(lock["archives"]) != set(KINDS):
        raise ValueError("expected exactly the Mach-O and x86_64 host archives")
    for entry in lock["archives"].values():
        if not re.fullmatch(r"[a-f0-9]{64}", entry["sha256"]) or type(entry["size"]) is not int or entry["size"] <= 0:
            raise ValueError("invalid archive hash or size")
    return lock


def archive_name(lock, kind):
    if kind not in KINDS:
        raise ValueError("unsupported archive kind")
    return f'darling-{lock["date"]}-{lock["commit"]}-{kind}.tar.xz'


def verify(path, entry):
    if path.stat().st_size != entry["size"]:
        raise ValueError(f"size mismatch: {path.name}")
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    if digest.hexdigest() != entry["sha256"]:
        raise ValueError(f"SHA-256 mismatch: {path.name}")


def fetch(lock, destination):
    destination.mkdir(parents=True, exist_ok=True)
    for kind in KINDS:
        name = archive_name(lock, kind)
        path = destination / name
        tmp = path.with_suffix(".part")
        try:
            subprocess.run([
                "curl", "--fail", "--silent", "--show-error", "--proto", "=https",
                "--connect-timeout", "30", "--max-time", "900", "--retry", "2",
                f'{BASE}/nightly/{lock["date"]}/{name}', "--output", str(tmp)
            ], check=True)
            verify(tmp, lock["archives"][kind])
            tmp.replace(path)
        finally:
            tmp.unlink(missing_ok=True)
    for kind in KINDS:
        verify(destination / archive_name(lock, kind), lock["archives"][kind])


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--lock", type=Path, required=True)
    p.add_argument("--destination", type=Path, required=True)
    args = p.parse_args()
    try:
        lock = load_lock(args.lock)
        fetch(lock, args.destination)
        print(json.dumps({"status": "verified", **lock}, indent=2))
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
        print(f"Nightly verification failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
