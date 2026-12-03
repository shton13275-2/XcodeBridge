#!/usr/bin/env python3
"""Collect read-only WSL2/Darling host diagnostics and probe prefix filesystem capabilities."""

from __future__ import annotations

import argparse
import json
import os
import platform
import shutil
import stat
import subprocess
import tempfile
from pathlib import Path


def _mount_info(path: Path):
    findmnt = shutil.which("findmnt")
    if findmnt:
        try:
            result = subprocess.run(
                [findmnt, "--noheadings", "--output", "FSTYPE,TARGET,OPTIONS", "--target", str(path)],
                capture_output=True, text=True, timeout=5, check=False,
            )
            if result.returncode == 0:
                return {"source": "findmnt", "value": result.stdout.strip()}
        except (OSError, subprocess.TimeoutExpired):
            pass
    stat_cmd = shutil.which("stat")
    if stat_cmd:
        try:
            result = subprocess.run(
                [stat_cmd, "-f", "-c", "%T", str(path)],
                capture_output=True, text=True, timeout=5, check=False,
            )
            if result.returncode == 0:
                return {"source": "stat", "filesystem_type": result.stdout.strip()}
        except (OSError, subprocess.TimeoutExpired):
            pass
    return {"source": None, "value": None}


def _xattr_probe(parent: Path):
    result = {"user_xattr": "not_tested", "trusted_xattr": "not_tested"}
    with tempfile.TemporaryDirectory(prefix="xcodebridge-xattr-", dir=str(parent)) as directory:
        target = Path(directory)
        for namespace, key in (
            ("user_xattr", "user.xcodebridge_probe"),
            ("trusted_xattr", "trusted.xcodebridge_probe"),
        ):
            try:
                os.setxattr(target, key, b"1")
                value = os.getxattr(target, key)
                os.removexattr(target, key)
                result[namespace] = "supported" if value == b"1" else "failed_readback"
            except OSError as exc:
                if exc.errno in (1, 13):
                    result[namespace] = "permission_denied"
                elif exc.errno in (95, 45):
                    result[namespace] = "unsupported"
                else:
                    result[namespace] = f"error:{exc.errno}:{exc.strerror}"
    return result


def inspect_environment(prefix_root: Path | None = None, env=None, system=None,
                        machine=None, release=None, proc_version=None):
    env = os.environ if env is None else env
    system = system or platform.system()
    machine = machine or platform.machine()
    release = release or platform.release()
    osrelease_path = Path("/proc/sys/kernel/osrelease")
    if proc_version is None:
        try:
            proc_version = osrelease_path.read_text(encoding="utf-8").strip()
        except OSError:
            proc_version = release

    marker = (release + " " + proc_version).lower()
    wsl_env = any(key in env for key in ("WSL_DISTRO_NAME", "WSL_INTEROP"))
    is_wsl = wsl_env or "microsoft" in marker
    is_wsl2 = "microsoft-standard-wsl2" in marker or "wsl2" in marker
    kernel_parts = release.split("-", 1)[0].split(".")
    try:
        kernel = [int(kernel_parts[0]), int(kernel_parts[1])]
    except (ValueError, IndexError):
        kernel = None

    target = prefix_root or Path(env.get("DPREFIX", str(Path.home() / ".darling"))).expanduser()
    target = target.expanduser().absolute()
    probe_parent = target
    while not probe_parent.exists() and probe_parent != probe_parent.parent:
        probe_parent = probe_parent.parent
    if not probe_parent.is_dir():
        probe_parent = Path.home()

    fuse_path = Path("/dev/fuse")
    try:
        fuse_stat = fuse_path.stat()
        fuse = {
            "exists": True,
            "is_character_device": stat.S_ISCHR(fuse_stat.st_mode),
            "readable": os.access(fuse_path, os.R_OK),
            "writable": os.access(fuse_path, os.W_OK),
        }
    except OSError as exc:
        fuse = {"exists": False, "error": f"{type(exc).__name__}: {exc}"}

    xattrs = _xattr_probe(probe_parent)
    darling = shutil.which("darling")
    darling_version = None
    if darling:
        try:
            version_result = subprocess.run(
                [darling, "--version"], capture_output=True, text=True,
                timeout=5, check=False,
            )
            darling_version = {
                "exit_code": version_result.returncode,
                "stdout": version_result.stdout.strip()[:1000],
                "stderr": version_result.stderr.strip()[:1000],
            }
        except (OSError, subprocess.TimeoutExpired) as exc:
            darling_version = {"error": f"{type(exc).__name__}: {exc}"}

    checks = {
        "linux": system == "Linux",
        "x86_64": machine.lower() in {"x86_64", "amd64"},
        "kernel_5_or_newer": kernel is not None and tuple(kernel) >= (5, 0),
        "wsl2_detected": is_wsl2,
        "prefix_parent_exists": probe_parent.exists(),
        "darling_on_path": darling is not None,
    }
    blockers = [name for name, passed in checks.items() if not passed]
    if is_wsl and not is_wsl2:
        blockers.append("wsl1_or_unrecognized_wsl_mode")
    if xattrs["trusted_xattr"] == "unsupported":
        blockers.append("trusted_xattr_unsupported")

    warnings = []
    if not fuse.get("is_character_device", False):
        warnings.append("/dev/fuse was not confirmed as a character device; recorded for investigation, not treated as a Darling runtime blocker.")
    if xattrs["trusted_xattr"] == "permission_denied":
        warnings.append("trusted.* xattr write was permission-denied; filesystem support remains unconfirmed.")
    elif xattrs["trusted_xattr"] != "supported":
        warnings.append("trusted.* xattr support was not confirmed.")

    return {
        "host": {
            "system": system,
            "machine": machine,
            "kernel_release": release,
            "proc_kernel_osrelease": proc_version,
            "wsl_detected": is_wsl,
            "wsl2_detected": is_wsl2,
            "wsl_distro_name": env.get("WSL_DISTRO_NAME"),
        },
        "darling": {"executable": darling, "version_probe": darling_version},
        "prefix_filesystem": {
            "requested_prefix_root": str(target),
            "tested_directory": str(probe_parent),
            "mount": _mount_info(probe_parent),
            "extended_attributes": xattrs,
            "directory_entry_d_type": "not directly tested by this diagnostic",
        },
        "fuse": fuse,
        "checks": checks,
        "blockers": sorted(set(blockers)),
        "warnings": warnings,
        "status": "ready_for_macho_probe" if not blockers else "prerequisites_not_confirmed",
        "limitations": [
            "A WSL2 marker does not prove every WSL2 kernel or filesystem configuration is compatible.",
            "The trusted.* xattr check may be inconclusive when run without sufficient privileges.",
            "This diagnostic does not test Darling startup or Mach-O execution.",
            "Directory-entry d_type support is reported as untested.",
        ],
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix-root", type=Path, default=None,
                        help="Darling prefix path whose filesystem should be inspected")
    args = parser.parse_args(argv)
    report = inspect_environment(prefix_root=args.prefix_root)
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0 if report["status"] == "ready_for_macho_probe" else 2


if __name__ == "__main__":
    raise SystemExit(main())
