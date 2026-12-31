"""Build a standalone, pinned upstream Darling DSYEV candidate; never replace Accelerate."""
import argparse
import hashlib
import json
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COMMIT = "e83c79472154e1f8defaf2c828b192dd4624c4ff"
SOURCE = "src/frameworks/Accelerate/vecLib/LAPACK/src/lapack_posv_syev.c"
SHA256 = "98d846b5f5d4f08f2c46a607480c3e2d2b7b9c8c89ef73ace8db2efd288129b7"
DARLING = "/opt/darling/bin/darling"
PROBE = ROOT / "tests/xb17/dsyev_candidate.c"
NAMES = ["dsyev", "dsyev_", "dsyev$NEWLAPACK"]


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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source", type=Path, help="optional local copy with the pinned SHA-256")
    p.add_argument("--native-only", action="store_true")
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    result = {"commit": COMMIT, "sha256": SHA256, "native_elf": "not_run",
              "darling_macho": "not_run", "accelerate_modified": False, "xcode_executed": False}
    try:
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
                macho(source, inc, root)
                result["darling_macho"] = "passed"
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        result["error"] = str(exc)
    finally:
        args.output.write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps(result, indent=2))
    return int("error" in result)


if __name__ == "__main__":
    raise SystemExit(main())
