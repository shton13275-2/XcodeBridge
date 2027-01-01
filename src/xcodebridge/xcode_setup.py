"""Local, opt-in Xcode preparation and Darling launch diagnostics."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, build_opener

DOWNLOAD_PAGE = "https://developer.apple.com/download/all/"
APPLE_HOSTS = {"download.developer.apple.com", "developer.apple.com",
               "download.apple.com", "downloads.apple.com"}
CPU_X86_64 = 0x01000007


def apple_url(url):
    """Accept HTTPS official download hosts only, including redirects."""
    parsed = urlsplit(url)
    if (parsed.scheme != "https" or parsed.hostname not in APPLE_HOSTS
            or parsed.username is not None or parsed.password is not None
            or parsed.port not in (None, 443)):
        raise ValueError("only official Apple HTTPS download hosts are accepted")
    return url


class AppleRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return super().redirect_request(req, fp, code, msg, headers, apple_url(newurl))


def check_digest(value):
    if not value or not re.fullmatch(r"[a-fA-F0-9]{64}", value):
        raise ValueError("provide a trusted SHA-256 for the XIP with --sha256")
    return value.lower()


def verify_archive(path, expected):
    expected = check_digest(expected)
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        if stream.read(4) != b"xar!":
            raise ValueError("not an XIP/XAR archive (possible sign-in page)")
        stream.seek(0)
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    if digest.hexdigest() != expected:
        raise ValueError("archive SHA-256 mismatch")


def download_archive(url, target, expected):
    apple_url(url)
    expected = check_digest(expected)
    opener = build_opener(AppleRedirect())
    # Exclusive temporary file; never overwrite or retain a failed download.
    with tempfile.TemporaryDirectory(dir=target.parent, prefix=".xcode-download-") as stage:
        temporary = Path(stage) / "download.xip"
        try:
            with opener.open(url, timeout=60) as response, temporary.open("xb") as out:
                apple_url(response.geturl())
                if response.read(4) != b"xar!":
                    raise ValueError("Apple returned non-XIP content; download using a signed-in browser")
                out.write(b"xar!")
                shutil.copyfileobj(response, out, 1024 * 1024)
        except OSError as exc:
            # Avoid reporting URL query parameters or redirects from exceptions.
            raise ValueError("official download failed; use a signed-in browser and --archive") from exc
        verify_archive(temporary, expected)
        # Same filesystem; exclusive link avoids replacing an existing archive.
        os.link(temporary, target)


def x86_64_executable(entry):
    """Check the actual x86_64 Mach-O executable header, not just a fat record."""
    thin = {b"\xcf\xfa\xed\xfe": "<", b"\xfe\xed\xfa\xcf": ">"}
    fat = {b"\xca\xfe\xba\xbe": (">", False), b"\xbe\xba\xfe\xca": ("<", False),
           b"\xca\xfe\xba\xbf": (">", True), b"\xbf\xba\xfe\xca": ("<", True)}
    with entry.open("rb") as f:
        total = entry.stat().st_size

        def executable_at(offset, size):
            if offset < 0 or size < 32 or offset + size > total:
                return False
            f.seek(offset)
            header = f.read(32)
            endian = thin.get(header[:4])
            if not endian or len(header) != 32:
                return False
            cpu, _, filetype, ncmds, sizeofcmds = struct.unpack_from(endian + "5I", header, 4)
            return (cpu == CPU_X86_64 and filetype == 2
                    and sizeofcmds <= size - 32 and ncmds <= sizeofcmds // 8)

        magic = f.read(4)
        if magic in thin:
            return executable_at(0, total)
        if magic not in fat:
            return False
        endian, wide = fat[magic]
        count_data = f.read(4)
        if len(count_data) != 4:
            return False
        count = struct.unpack(endian + "I", count_data)[0]
        fmt = endian + ("IIQQII" if wide else "IIIII")
        record_size = struct.calcsize(fmt)
        if not 1 <= count <= 128 or 8 + count * record_size > total:
            return False
        records = f.read(count * record_size)
        for i in range(count):
            cpu, _, offset, size, *_ = struct.unpack_from(fmt, records, i * record_size)
            if cpu == CPU_X86_64 and offset >= 8 + count * record_size and executable_at(offset, size):
                return True
        return False


def inspect_bundle(bundle):
    root = bundle.resolve(strict=True)
    if not root.is_dir():
        raise ValueError("bundle is not a directory")
    plist = (root / "Contents/Info.plist").resolve(strict=True)
    if not plist.is_relative_to(root):
        raise ValueError("Info.plist points outside bundle")
    with plist.open("rb") as f:
        info = plistlib.load(f)
    if info.get("CFBundleIdentifier") != "com.apple.dt.Xcode":
        raise ValueError("not an Xcode bundle identifier")
    name = info.get("CFBundleExecutable")
    if not isinstance(name, str) or not name or name in (".", "..") or Path(name).name != name:
        raise ValueError("invalid bundle executable name")
    entry = (root / "Contents/MacOS" / name).resolve(strict=True)
    if not entry.is_relative_to(root) or not entry.is_file():
        raise ValueError("executable points outside bundle")
    if not x86_64_executable(entry):
        raise ValueError("no valid x86_64 executable header; this Darling route requires x86_64")
    return {"bundle": str(root), "entry": str(entry.relative_to(root)),
            "version": info.get("CFBundleShortVersionString"),
            "build": info.get("DTXcodeBuild") or info.get("CFBundleVersion"),
            "x86_64": True, "signature_verified": False}


def discover(directories, version=None):
    candidates = {}
    for folder in directories:
        for candidate in sorted(folder.glob("Xcode*.app")):
            try:
                info = inspect_bundle(candidate)
            except (OSError, ValueError, plistlib.InvalidFileException):
                continue
            if version is None or info["version"] == version:
                candidates[info["bundle"]] = info
    if len(candidates) > 1:
        raise ValueError("multiple compatible Xcode bundles; select with --bundle or --version")
    return next(iter(candidates.values()), None)


def extract_archive(archive, workdir, expected, extractor=None, version=None):
    verify_archive(archive, expected)
    # Extraction stays outside the repo, into a fresh directory. No CI transfer.
    with tempfile.TemporaryDirectory(dir=workdir, prefix=".xcode-stage-") as tmp:
        stage = Path(tmp)
        if sys.platform == "darwin":
            subprocess.run(["/usr/bin/xip", "--expand", str(archive)], cwd=stage, check=True)
        elif sys.platform.startswith("linux"):
            bsdtar = shutil.which("bsdtar")
            if not bsdtar:
                raise ValueError("install libarchive-tools (bsdtar) in WSL before extraction")
            command = [bsdtar, "-xf", "-", "-C", str(stage), "--no-same-owner"]
            if extractor is None:
                from xcodebridge.xip_decode import xip_chunks
                # Stream the bounded in-tree decoder directly into libarchive.
                with subprocess.Popen(command, stdin=subprocess.PIPE) as unpack:
                    try:
                        with unpack.stdin:
                            for chunk in xip_chunks(archive):
                                unpack.stdin.write(chunk)
                    except BaseException:
                        if unpack.poll() is None:
                            unpack.kill()
                        unpack.wait()
                        raise
                    if unpack.wait():
                        raise ValueError("archive extraction failed")
            else:
                if not extractor.is_file():
                    raise ValueError("external XIP decoder does not exist")
                with subprocess.Popen([sys.executable, str(extractor), "-f", str(archive)],
                                      stdout=subprocess.PIPE) as decoder:
                    try:
                        subprocess.run(command, stdin=decoder.stdout, check=True)
                    finally:
                        decoder.stdout.close()
                        if decoder.poll() is None and sys.exc_info()[0] is not None:
                            decoder.kill()
                        decoder.wait()
                    if decoder.returncode:
                        raise ValueError("XIP decoder failed")
        else:
            raise ValueError("use WSL2/Linux or macOS for XIP extraction")
        info = discover([stage], version)
        if not info:
            raise ValueError("extractor did not produce a compatible Xcode bundle")
        source = Path(info["bundle"])
        if source.parent != stage:
            raise ValueError("extracted bundle points outside staging directory")
        destination = workdir / source.name
        if destination.exists() or destination.is_symlink():
            raise ValueError("destination already exists; not overwriting")
        source.rename(destination)
    return inspect_bundle(destination)


def prepare(args):
    report = {"status": "blocked", "launch_attempted": False, "xcode_executed": False, "runtime_verified": False,
              "official_download_page": DOWNLOAD_PAGE}
    try:
        workdir = args.workdir.expanduser().resolve()
        if args.bundle:
            info = inspect_bundle(args.bundle)
            if args.version and info["version"] != args.version:
                raise ValueError("explicit bundle does not match requested Xcode version")
        elif args.archive or args.download_url:
            if os.environ.get("GITHUB_ACTIONS") == "true":
                raise ValueError("XIP acquisition/extraction is local-only; CI remains metadata-only")
            if not hasattr(os, "geteuid") or os.geteuid() == 0:
                raise ValueError("run archive preparation as an ordinary Linux/WSL2 or macOS user")
            workdir.mkdir(parents=True, exist_ok=True)
            if args.download_url:
                archive = workdir / "Xcode.xip"
                if not archive.exists():
                    download_archive(args.download_url, archive, args.sha256)
            else:
                archive = args.archive.expanduser().resolve(strict=True)
            info = extract_archive(archive, workdir, args.sha256, args.extractor, args.version)
        else:
            info = discover([workdir, *args.search_dir, Path.home() / "Applications",
                             Path.home() / "Downloads", Path("/Applications")], args.version)
            if info is None:
                raise ValueError("Xcode not found; supply an official local XIP or bundle")
        report.update(status="prepared", bundle=info)
        if args.version and info["version"] != args.version:
            raise ValueError("prepared bundle does not match requested Xcode version")
        if args.execute:
            if os.environ.get("GITHUB_ACTIONS") == "true":
                raise ValueError("actual Xcode execution is local-only")
            if not sys.platform.startswith("linux") or os.geteuid() == 0:
                raise ValueError("run Darling on Linux/WSL2 as an ordinary user")
            if not args.darling.is_file() or not os.access(args.darling, os.X_OK):
                raise ValueError("Darling executable not found; set --darling")
            from xcodebridge.app_launch import launch
            result = launch(info["bundle"], args.darling, args.timeout,
                            entry_only=not args.full_preflight,
                            bundle_developer_dir=not args.default_developer_dir,
                            probe_toolchain=not args.default_developer_dir)
            # The existing launch API does not prove any app window or runtime success.
            report.update(status="launch_diagnostic", launch=result,
                          launch_attempted=result.get("status") in {"exited", "timeout", "launcher_error"})
    except (OSError, ValueError, subprocess.SubprocessError, plistlib.InvalidFileException) as exc:
        report.update(status="blocked", error=str(exc))
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    sources = parser.add_mutually_exclusive_group()
    sources.add_argument("--bundle", type=Path)
    sources.add_argument("--archive", type=Path)
    sources.add_argument("--download-url")
    parser.add_argument("--sha256")
    parser.add_argument("--extractor", type=lambda p: Path(p).expanduser().resolve())
    parser.add_argument("--workdir", type=Path, default=Path.home() / ".local/share/xcodebridge")
    parser.add_argument("--search-dir", type=Path, action="append", default=[])
    parser.add_argument("--version")
    parser.add_argument("--darling", type=Path, default=Path("/opt/darling/bin/darling"))
    parser.add_argument("--timeout", type=int, default=30, choices=range(1, 301), metavar="SECONDS")
    parser.add_argument("--execute", action="store_true")
    parser.add_argument("--default-developer-dir", action="store_true",
                        help="retain Darling default developer directory for comparison")
    parser.add_argument("--full-preflight", action="store_true",
                        help="scan all bundle Mach-O files before attempting launch")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    report = prepare(args)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
        f.write("\n")
    print(report["status"], report.get("error", ""))
    if report["status"] == "prepared":
        return 0
    if report["status"] == "launch_diagnostic":
        launch = report["launch"]
        return int(launch.get("status") != "exited" or launch.get("exit_code") != 0)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
