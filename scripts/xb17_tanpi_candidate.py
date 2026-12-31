"""Prepare a math-only overlay on a disposable runner; never install as this user."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from xb17_dsyev_candidate import ensure_disposable, rewrite_dylib_id, run, tbd

ROOT = Path(__file__).resolve().parents[1]
DARLING_ROOT = Path("/opt/darling/libexec/darling")
SYSTEM = "/usr/lib/libSystem.B.dylib"
MATH = "/usr/lib/system/libsystem_m.dylib"
ALIAS = "/usr/lib/system/xb17math.dylib"
MAGIC = bytes.fromhex("cffaedfe07000001")
NAMES = ("overlay.dylib", "stock-alias.dylib", "probe-tanpi")
SOURCE = ROOT / "tests/xb17/tanpi_compat.c"
PROBE = ROOT / "tests/xb17/tanpi_probe.c"
EXPORTS = {"___tanpi", "__simd_sin_f4", "__simd_cos_f4", "__simd_pow_f4"}
SCALAR_IMPORTS = {"_sinf", "_cosf", "_powf"}


def nm_names(text):
    return {line.split()[-1] for line in text.splitlines() if line.strip()}


def verify_stock_exports(text):
    symbols = nm_names(text)
    if EXPORTS & symbols:
        raise ValueError("original math provider already defines candidate export; reassess overlay")
    if not SCALAR_IMPORTS <= symbols:
        raise ValueError("stock math provider missing required scalar exports")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_commands(path):
    return subprocess.run(["llvm-objdump", "--macho", "--arch=x86_64",
                           "--private-headers", str(path)], check=True,
                          capture_output=True, timeout=30, text=True).stdout


def commands(text, kind):
    return [section for section in re.split(r"(?m)^Load command \d+\s*$", text)
            if re.search(r"(?m)^\s*cmd\s+" + re.escape(kind) + r"\s*$", section)]


def name(section):
    match = re.search(r"(?m)^\s*name (\S+) \(offset \d+\)\s*$", section)
    return match[1] if match else None


def provider_version(text):
    ids = commands(text, "LC_ID_DYLIB")
    if len(ids) != 1 or name(ids[0]) != MATH:
        raise ValueError("unexpected libsystem_m identity")
    versions = []
    for label in ("current", "compatibility"):
        match = re.search(r"(?m)^\s*"+label+r" version (\d+(?:\.\d+){0,2})\s*$", ids[0])
        if not match:
            raise ValueError("missing original math provider version")
        versions.append(match[1])
    return versions


def prepare(folder, tmp, result):
    ensure_disposable()
    system = (DARLING_ROOT / SYSTEM.lstrip("/")).resolve(strict=True)
    stock = (DARLING_ROOT / MATH.lstrip("/")).resolve(strict=True)
    if not all(p.is_relative_to(DARLING_ROOT.resolve()) and p.is_file() for p in (system, stock)):
        raise ValueError("unexpected provider path")
    if stock.parent != (DARLING_ROOT / ALIAS.lstrip("/")).parent:
        raise ValueError("math alias must be beside original provider")
    # Verify the actual pinned runtime reexports the specific math provider.
    if MATH not in [name(s) for s in commands(load_commands(system), "LC_REEXPORT_DYLIB")]:
        raise ValueError("libSystem does not directly reexport the expected math provider")
    result["system_reexports_math"] = True
    stock_hash = sha(stock)
    original = tmp / "math-stock.dylib"
    with stock.open("rb") as f:
        magic = f.read(8)
    if magic == MAGIC:
        shutil.copy2(stock, original)
    elif magic[:4] in (bytes.fromhex("cafebabe"), bytes.fromhex("cafebabf"),
                       bytes.fromhex("bebafeca"), bytes.fromhex("bfbafeca")):
        run(["llvm-lipo", stock, "-thin", "x86_64", "-output", original])
    else:
        raise ValueError("unexpected original math architecture")
    current, compatibility = provider_version(load_commands(original))
    # Reject replacing an already-implemented native export.
    symbols = subprocess.run(["llvm-nm", "--defined-only", "--extern-only", str(original)],
                             check=True, capture_output=True, text=True, timeout=30).stdout
    verify_stock_exports(symbols)
    rewrite_dylib_id(original, MATH, ALIAS)
    alias_tbd = tmp / "math-alias.tbd"
    tbd(alias_tbd, ALIAS, sorted(SCALAR_IMPORTS | {"_tan", "_sqrt"}), current=current)
    wrapper = tmp / "math-overlay.dylib"
    obj = tmp / "tanpi.o"
    common = ["clang", "-target", "x86_64-apple-macos11", "-ffreestanding",
              "-fno-builtin", "-fno-stack-protector", "-O2", "-Wall", "-Wextra", "-Werror", "-c"]
    run([*common, SOURCE, "-o", obj])
    undefined = subprocess.run(["llvm-nm", "--undefined-only", str(obj)], check=True,
                               capture_output=True, text=True, timeout=30).stdout
    if nm_names(undefined) != SCALAR_IMPORTS:
        raise ValueError("math candidate scalar dependency set mismatch")
    export = tmp / "math-exports.txt"
    export.write_text("\n".join(sorted(EXPORTS)) + "\n")
    link = ["ld64.lld", "-arch", "x86_64", "-platform_version", "macos", "11.0", "11.0"]
    run([*link, "-dylib", "-install_name", MATH, "-current_version", current,
         "-compatibility_version", compatibility, "-exported_symbols_list", export,
         "-reexport_library", alias_tbd, "-o", wrapper, obj])
    wrapper_undefined = subprocess.run(
        ["llvm-nm", "--undefined-only", str(wrapper)], check=True,
        capture_output=True, timeout=30, text=True).stdout
    if nm_names(wrapper_undefined) != SCALAR_IMPORTS:
        raise ValueError("math wrapper must bind only the three scalar imports")
    if ALIAS not in [name(s) for s in commands(load_commands(wrapper), "LC_REEXPORT_DYLIB")]:
        raise ValueError("math wrapper does not reexport original alias")
    system_tbd = tmp / "libSystem.tbd"
    tbd(system_tbd, SYSTEM, sorted(EXPORTS | SCALAR_IMPORTS | {"_tan", "_sqrt", "_puts", "dyld_stub_binder"}))
    probe, pobj = tmp / "probe-tanpi", tmp / "probe.o"
    run([*common, PROBE, "-o", pobj])
    run([*link, "-e", "_main", "-o", probe, pobj, system_tbd])
    if SYSTEM not in [name(s) for s in commands(load_commands(probe), "LC_LOAD_DYLIB")]:
        raise ValueError("math probe does not directly link libSystem")
    folder.mkdir(mode=0o700, exist_ok=False)
    files = {}
    for n, f in zip(NAMES, (wrapper, original, probe)):
        if f.read_bytes()[:8] != MAGIC:
            raise ValueError("expected x86_64 Mach-O")
        shutil.copy2(f, folder / n)
        files[n] = sha(folder / n)
    (folder / "manifest.json").write_text(json.dumps(
        {"schema": 2, "stock_sha256": stock_hash, "files": files}, indent=2) + "\n")
    result["prepared"] = True
    result["candidate_exports"] = sorted(EXPORTS)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--prepare-dir", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    result = {"native": "not_run", "prepared": False, "activated": False}
    try:
        ensure_disposable()
        with tempfile.TemporaryDirectory(prefix="xb17-tanpi-") as d:
            tmp = Path(d)
            native = tmp / "native"
            run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-fno-builtin",
                 "-DXB17_HOST", SOURCE, PROBE, "-lm", "-o", native])
            run([native])
            result["native"] = "passed"
            prepare(args.prepare_dir, tmp, result)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        result["error"] = str(exc)
    finally:
        args.output.write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps(result))
    return int("error" in result)


if __name__ == "__main__":
    raise SystemExit(main())
