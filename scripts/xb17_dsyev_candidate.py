"""Build pinned Darling compatibility candidates and optionally test a temporary CI-only provider overlay."""
import argparse
import hashlib
import json
import os
import shutil
from pathlib import Path
import shlex
import subprocess
import struct
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COMMIT = "e83c79472154e1f8defaf2c828b192dd4624c4ff"
SOURCE = "src/frameworks/Accelerate/vecLib/LAPACK/src/lapack_posv_syev.c"
SHA256 = "98d846b5f5d4f08f2c46a607480c3e2d2b7b9c8c89ef73ace8db2efd288129b7"
DARLING = "/opt/darling/bin/darling"
PROBE = ROOT / "tests/xb17/dsyev_candidate.c"
ACCELERATE = "/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
STOCK_ALIAS = "/System/Library/Frameworks/Accelerate.framework/Versions/A/XB17Stock"
DARLING_ROOT = Path("/opt/darling/libexec/darling")
VIMAGE_COMMIT = "fd55f3a041213c405c71218fee37010920f9ac4e"
VIMAGE_SOURCE = "src/frameworks/Accelerate/vImage/src/vImageVectorHalf.c"
VIMAGE_SHA256 = "3f5860af0ba8dd67512af54b7c20dc474cb360282043a443b5a53e4284778205"


def run(args, timeout=90):
    print("+", shlex.join(map(str, args)), flush=True)
    subprocess.run(list(map(str, args)), check=True, timeout=timeout)


def verify(source):
    if hashlib.sha256(source.read_bytes()).hexdigest() != SHA256:
        raise ValueError("pinned upstream source SHA-256 mismatch")


def headers(root):
    """Only build declarations; no Apple SDK, header or binary is copied."""
    inc = root / "include"
    (inc / "LAPACK").mkdir(parents=True)
    (inc / "LAPACK/LAPACK.h").write_text("/* This source defines its own routines. */\n")
    return inc


def cross_headers(inc):
    declarations = {
        "ctype.h": "int toupper(int);",
        "math.h": "double sqrt(double); double fabs(double); double fmax(double,double);\n#define isfinite(x) __builtin_isfinite(x)",
        "stdlib.h": "#include <stddef.h>\nvoid *malloc(size_t); void free(void *);",
        "stdio.h": "int printf(const char *, ...);",
        "dlfcn.h": "void *dlopen(const char *, int); void *dlsym(void *, const char *); char *dlerror(void); int dlclose(void *);",
    }
    for name, text in declarations.items():
        (inc / name).write_text(text + "\n")


def native(source, inc, root):
    lib, probe = root / "libcandidate.so", root / "probe-elf"
    run(["cc", "-std=c11", "-O1", "-fPIC", "-shared", "-I", inc,
         source, "-lm", "-o", lib])
    run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DXB17_ELF",
         PROBE, "-ldl", "-lm", "-o", probe])
    run([probe, lib])


def macho(source, inc, root):
    cross_headers(inc)
    # SDK-free linkage against public C/libSystem names, not a vendor SDK.
    tbd = root / "libSystem.tbd"
    tbd.write_text("""--- !tapi-tbd
tbd-version: 4
targets: [ x86_64-macos ]
install-name: /usr/lib/libSystem.B.dylib
current-version: 1.0
compatibility-version: 1.0
exports:
  - targets: [ x86_64-macos ]
    symbols: [ _toupper, _sqrt, _fabs, _fmax, _malloc, _free, _printf, _puts, _dlopen, _dlsym, _dlclose, _dlerror, _memcpy, _memset, _memmove, _bzero, dyld_stub_binder ]
...
""")
    common = ["clang", "-target", "x86_64-apple-macos11", "-ffreestanding",
              "-fno-stack-protector", "-O1", "-I", inc, "-c"]
    obj, pobj = root / "candidate.o", root / "probe.o"
    lib, probe = root / "libXB17DSYEV.dylib", root / "probe-macho"
    run([*common, source, "-o", obj])
    run([*common, "-Wall", "-Wextra", "-Werror", PROBE, "-o", pobj])
    link = ["ld64.lld", "-arch", "x86_64", "-platform_version", "macos",
            "11.0", "11.0", "-L", root, "-lSystem"]
    run([*link, "-dylib", "-install_name", "@rpath/libXB17DSYEV.dylib", "-o", lib, obj])
    run([*link, "-e", "_main", "-o", probe, pobj])
    for f in (lib, probe):
        if f.read_bytes()[:8] != bytes.fromhex("cffaedfe07000001"):
            raise ValueError(f"not an x86_64 Mach-O: {f.name}")
    run([DARLING, "shell", "/bin/sh", "-c",
         shlex.join(["/Volumes/SystemRoot" + str(probe), "/Volumes/SystemRoot" + str(lib)])])
    return obj, probe, common, link


def guest(probe, *args):
    run([DARLING, "shell", "/bin/sh", "-c",
         shlex.join(["/Volumes/SystemRoot" + str(probe), *args])])


def tbd(path, install_name, symbols, current="4.0"):
    path.write_text(
        "--- !tapi-tbd\ntbd-version: 4\ntargets: [ x86_64-macos ]\n"
        f"install-name: {install_name}\ncurrent-version: {current}\n"
        "compatibility-version: 1.0\nexports:\n  - targets: [ x86_64-macos ]\n"
        "    symbols: [ " + ", ".join(symbols) + " ]\n...\n")


def stop_darling():
    subprocess.run([DARLING, "shutdown"], check=False, timeout=30)


def ensure_disposable():
    # Never perform an in-place provider experiment on a developer's machine.
    if (os.environ.get("GITHUB_ACTIONS") != "true" or
            os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted" or
            os.environ.get("XB17_DISPOSABLE_PROVIDER_TEST") != "1"):
        raise ValueError("provider overlay requires an explicitly enabled disposable hosted CI runner")


def rewrite_dylib_id(path, old, new):
    """Edit only the existing LC_ID_DYLIB string in a thin x86_64 dylib."""
    data = bytearray(path.read_bytes())
    if len(data) < 32 or data[:8] != bytes.fromhex("cffaedfe07000001"):
        raise ValueError("expected thin x86_64 Mach-O")
    filetype, count, size = struct.unpack_from("<III", data, 12)
    if filetype != 6 or size > len(data) - 32 or count > size // 8:
        raise ValueError("invalid dylib header")
    end, pos, ids = 32 + size, 32, []
    for _ in range(count):
        if pos + 8 > end:
            raise ValueError("truncated load command")
        cmd, length = struct.unpack_from("<II", data, pos)
        if length < 8 or length % 8 or pos + length > end:
            raise ValueError("invalid load command size")
        if cmd == 0xd:
            if length < 24:
                raise ValueError("invalid LC_ID_DYLIB")
            offset = struct.unpack_from("<I", data, pos + 8)[0]
            if not 24 <= offset < length:
                raise ValueError("invalid dylib name offset")
            ids.append((pos + offset, pos + length))
        pos += length
    if pos != end or len(ids) != 1:
        raise ValueError("expected exactly one dylib ID")
    start, stop = ids[0]
    nul = data.find(b"\0", start, stop)
    if nul < 0 or data[start:nul] != old.encode():
        raise ValueError("unexpected original dylib ID")
    replacement = new.encode() + b"\0"
    if len(replacement) > nul - start + 1:
        raise ValueError("replacement ID exceeds original string")
    data[start:nul + 1] = replacement.ljust(nul - start + 1, b"\0")
    path.write_bytes(data)


def provider_overlay(root, inc, built, result, prepared_output=None, prepare_only=False):
    ensure_disposable()
    obj, dynamic_probe, common, link = built
    result["provider_overlay"] = "building"
    result["vimage_status"] = "upstream_abort_placeholders_only"
    result["vimage_called"] = False
    result["provider_restored"] = False
    vimage, vobj = root / "vimage.c", root / "vimage.o"
    run(["curl", "--fail", "--silent", "--show-error", "--proto", "=https",
         "--connect-timeout", "15", "--max-time", "60",
         f"https://raw.githubusercontent.com/darlinghq/darling/{VIMAGE_COMMIT}/{VIMAGE_SOURCE}",
         "-o", vimage])
    if hashlib.sha256(vimage.read_bytes()).hexdigest() != VIMAGE_SHA256:
        raise ValueError("pinned vImage source SHA-256 mismatch")
    # Darwin stdio's stderr macro uses the exported __stderrp pointer.
    (inc / "stdio.h").write_text(
        "typedef struct xb17_FILE FILE; extern FILE *__stderrp;\n"
        "#define stderr __stderrp\n"
        "int fprintf(FILE *, const char *, ...); int printf(const char *, ...);\n")
    with (inc / "stdlib.h").open("a") as f:
        f.write("void abort(void) __attribute__((noreturn));\n")
    libsystem = root / "libSystem.tbd"
    libsystem.write_text(libsystem.read_text().replace(
        "_printf, _puts", "_printf, _fprintf, ___stderrp, _abort, _puts"))
    run([*common, vimage, "-o", vobj])

    source = ROOT / "tests/xb17/accelerate_provider.c"
    preserved = root / "probe-preserved"
    run([*common, "-Wall", "-Wextra", "-Werror", "-DXB17_BASELINE",
         source, "-o", root / "preserved.o"])
    run([*link, "-e", "_main", "-o", preserved, root / "preserved.o"])
    guest(preserved)
    result["original_exports_before"] = "passed"

    # The original umbrella is retained, with a separate LC_ID_DYLIB and
    # same directory so @loader_path references retain their meaning.
    stock_path = DARLING_ROOT / ACCELERATE.lstrip("/")
    stock = stock_path.resolve(strict=True)
    alias = DARLING_ROOT / STOCK_ALIAS.lstrip("/")
    backup = stock.with_name(stock.name + ".xb17-ci-backup")
    if not stock.is_file() or not stock.is_relative_to(DARLING_ROOT.resolve()):
        raise ValueError("unexpected Darling provider path")
    if alias.exists() or alias.is_symlink() or backup.exists() or backup.is_symlink():
        raise ValueError("provider experiment refuses a stale alias or backup")
    stock_hash = hashlib.sha256(stock.read_bytes()).hexdigest()
    original = root / "stock-x86_64.dylib"
    with stock.open("rb") as f:
        magic = f.read(8)
    if magic == bytes.fromhex("cffaedfe07000001"):
        shutil.copy2(stock, original)
    elif magic[:4] in (bytes.fromhex("cafebabe"), bytes.fromhex("cafebabf"),
                       bytes.fromhex("bebafeca"), bytes.fromhex("bfbafeca")):
        run(["llvm-lipo", stock, "-thin", "x86_64", "-output", original])
    else:
        raise ValueError("unexpected original Accelerate architecture")
    rewrite_dylib_id(original, ACCELERATE, STOCK_ALIAS)
    run(["llvm-objdump", "--macho", "--dylib-id", original])

    # Reexport the original image. Only the exact five new symbols are
    # defined locally; other original exports are delegated through dyld.
    stock_tbd = root / "stock.tbd"
    tbd(stock_tbd, STOCK_ALIAS, ["_dsyev_"])
    exported = root / "overlay-exports.txt"
    symbols = ["_dsyev", "_dsyev_", "_dsyev$NEWLAPACK",
               "_vImageDecodeVectorHalf", "_vImageEncodeVectorHalf"]
    exported.write_text("\n".join(symbols) + "\n")
    wrapper = root / "Accelerate-overlay.dylib"
    run([*link, "-dylib", "-install_name", ACCELERATE,
         "-compatibility_version", "1.0", "-current_version", "4.0",
         "-exported_symbols_list", exported, "-reexport_library", stock_tbd,
         "-o", wrapper, obj, vobj])
    run(["llvm-objdump", "--macho", "--dylibs-used", wrapper])

    # The direct consumer binds to the original Accelerate install name, not
    # to the candidate filename or a flat-namespace/interposition workaround.
    consumer_tbd = root / "consumer-accelerate.tbd"
    tbd(consumer_tbd, ACCELERATE, ["_dsyev_", "_dsyev$NEWLAPACK"])
    direct = root / "probe-direct"
    run([*common, "-Wall", "-Wextra", "-Werror", source, "-o", root / "direct.o"])
    run([*link, "-e", "_main", "-o", direct, root / "direct.o", consumer_tbd])
    run(["llvm-objdump", "--macho", "--dylibs-used", direct])

    if prepare_only:
        # Build as the unprivileged user; root will independently check both
        # consumers and restore the provider. No sudo grant is needed here.
        save_prepared(prepared_output, stock_hash, wrapper, original, direct, dynamic_probe)
        result["prepared_overlay"] = "prepared_not_activated"
        result["provider_overlay"] = "awaiting_root_verification"
        return

    stop_darling()
    try:
        run(["sudo", "-n", "install", "-m", "0755", original, alias])
        run(["sudo", "-n", "mv", stock, backup])
        run(["sudo", "-n", "install", "-m", "0755", wrapper, stock])
        result["accelerate_modified"] = True
        guest(dynamic_probe, ACCELERATE)
        result["accelerate_dsyev_dlsym"] = "passed"
        guest(direct)
        result["accelerate_two_level_binding"] = "passed"
        result["original_exports_after"] = "passed"
        result["provider_overlay"] = "passed"
    finally:
        try:
            stop_darling()
        finally:
            try:
                if backup.exists():
                    run(["sudo", "-n", "mv", "-f", backup, stock])
            finally:
                if alias.exists():
                    run(["sudo", "-n", "rm", "-f", alias])
        if hashlib.sha256(stock.read_bytes()).hexdigest() != stock_hash:
            raise ValueError("original Accelerate restoration verification failed")
        if backup.exists() or alias.exists():
            raise ValueError("provider experiment did not remove its temporary files")
        result["provider_restored"] = True
        print("ORIGINAL_ACCELERATE_RESTORED", flush=True)
    if prepared_output is not None:
        save_prepared(prepared_output, stock_hash, wrapper, original, direct, dynamic_probe)
        result["prepared_overlay"] = "saved_after_verified_restoration"


def save_prepared(folder, stock_hash, wrapper, original, direct, dynamic):
    folder.mkdir(mode=0o700, parents=False, exist_ok=False)
    source_files = {"overlay.dylib": wrapper, "stock-alias.dylib": original,
                    "probe-direct": direct, "probe-dynamic": dynamic}
    hashes = {}
    for name, source in source_files.items():
        target = folder / name
        shutil.copy2(source, target)
        hashes[name] = hashlib.sha256(target.read_bytes()).hexdigest()
    (folder / "manifest.json").write_text(json.dumps(
        {"schema": 2, "stock_sha256": stock_hash, "files": hashes}, indent=2) + "\n")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source", type=Path, help="optional local copy with the pinned SHA-256")
    p.add_argument("--native-only", action="store_true")
    p.add_argument("--provider-overlay", action="store_true", help="disposable hosted CI only")
    p.add_argument("--prepare-overlay-dir", type=Path, help="save candidate files locally on disposable CI only")
    p.add_argument("--prepare-only", action="store_true", help="build without modifying the provider")
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    result = {"commit": COMMIT, "sha256": SHA256, "native_elf": "not_run",
              "darling_macho": "not_run", "accelerate_modified": False, "xcode_executed": False}
    try:
        if args.prepare_overlay_dir is not None and not args.provider_overlay:
            raise ValueError("prepare-overlay-dir requires provider-overlay")
        if args.prepare_only and args.prepare_overlay_dir is None:
            raise ValueError("prepare-only requires prepare-overlay-dir")
        if args.provider_overlay:
            ensure_disposable()
            if args.native_only:
                raise ValueError("provider overlay requires the Mach-O test")
        with tempfile.TemporaryDirectory(prefix="xb17-dsyev-") as directory:
            root = Path(directory)
            source = root / "candidate.c"
            if args.source:
                source.write_bytes(args.source.read_bytes())
            else:
                url = f"https://raw.githubusercontent.com/darlinghq/darling/{COMMIT}/{SOURCE}"
                run(["curl", "--fail", "--silent", "--show-error", "--proto", "=https",
                     "--connect-timeout", "15", "--max-time", "60", url, "-o", source])
            verify(source)
            inc = headers(root)
            native(source, inc, root)
            result["native_elf"] = "passed"
            if not args.native_only:
                built = macho(source, inc, root)
                result["darling_macho"] = "passed"
                if args.provider_overlay:
                    provider_overlay(root, inc, built, result, args.prepare_overlay_dir, args.prepare_only)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        result["error"] = str(exc)
    finally:
        args.output.write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps(result, indent=2))
    return int("error" in result)


if __name__ == "__main__":
    raise SystemExit(main())
