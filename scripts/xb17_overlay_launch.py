"""XB17: a disposable WSL2 provider experiment with an unprivileged consumer.

Only a locally prepared, independently tested Darling overlay is used. No persistent install,
no guessed vImage ABI and no launch-success claim. Root owns restoration;
the actual app and direct consumer have neither sudo nor runner secrets.
"""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
import re
from pathlib import Path
import shlex
import signal
import socket
import stat
import subprocess

HOME = Path("/home/xb16ci")
PREPARED = HOME / "xb17-prepared-overlay"
MATH_PREPARED = HOME / "xb17-prepared-math"
DARLING = "/opt/darling/bin/darling"
ROOT = Path("/opt/darling/libexec/darling")
PROVIDER = ROOT / "System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
ALIAS = PROVIDER.with_name("XB17Stock")
MATH_PROVIDER = ROOT / "usr/lib/system/libsystem_m.dylib"
MATH_ALIAS = MATH_PROVIDER.with_name("xb17math.dylib")
MATH_NAMES = ("overlay.dylib", "stock-alias.dylib", "probe-tanpi")
MAGIC = bytes.fromhex("cffaedfe07000001")
LIMIT = 128 * 1024 * 1024
NAMES = ("overlay.dylib", "stock-alias.dylib", "probe-direct", "probe-dynamic")


def digest(data):
    return hashlib.sha256(data).hexdigest()


def bounded_read(path, limit=LIMIT):
    """Read a regular file, not a symlink, FIFO, device or unbounded input."""
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, "rb") as f:
        info = os.fstat(f.fileno())
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= limit:
            raise ValueError("invalid prepared file")
        data = f.read(limit + 1)
        if len(data) != info.st_size or len(data) > limit:
            raise ValueError("prepared file changed or oversized")
        return data


def load_prepared(folder, names=NAMES):
    obj = json.loads(bounded_read(folder / "manifest.json", 8192))
    if obj.get("schema") != 2 or set(obj.get("files", {})) != set(names):
        raise ValueError("invalid overlay manifest")
    if not isinstance(obj.get("stock_sha256"), str) or len(obj["stock_sha256"]) != 64:
        raise ValueError("invalid original digest")
    files = {}
    for name in names:
        data = bounded_read(folder / name)
        if not data.startswith(MAGIC) or digest(data) != obj["files"][name]:
            raise ValueError("prepared Mach-O hash or architecture mismatch")
        files[name] = data
    return obj["stock_sha256"], files


def write_new(path, data):
    # Only create a new root-owned file; don't follow or replace a stale path.
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o755)
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
    except BaseException:
        path.unlink()
        raise


@contextmanager
def activated(stock, alias, expected, files, report):
    backup = stock.with_name(stock.name + ".xb17-actual-backup")
    if os.path.lexists(backup) or os.path.lexists(alias):
        raise ValueError("stale overlay or backup")
    if digest(bounded_read(stock)) != expected:
        raise ValueError("original provider no longer matches verified digest")
    try:
        write_new(alias, files["stock-alias.dylib"])
        os.rename(stock, backup)
        write_new(stock, files["overlay.dylib"])
        report["provider_installed"] = True
        yield
    finally:
        # The paths are root-owned and were checked absent above. Check
        # existence rather than flags that a signal could interrupt between
        # a successful rename/create and the subsequent assignment.
        try:
            if os.path.lexists(backup):
                os.replace(backup, stock)
        finally:
            if os.path.lexists(alias):
                alias.unlink()
        if digest(bounded_read(stock)) != expected or os.path.lexists(alias) or os.path.lexists(backup):
            raise ValueError("original provider restoration failed")
        report["provider_restored"] = True


def user_command(*args):
    # Don't pass CI credentials, transfer passphrase, root HOME or PATH.
    return ["runuser", "-u", "xb16ci", "--", "env", "-i",
            "HOME=" + str(HOME), "USER=xb16ci", "LOGNAME=xb16ci",
            "PATH=/usr/local/bin:/usr/bin:/bin", "XAUTHLOCALHOSTNAME=" + socket.gethostname(),
            "PYTHONPATH=" + str(HOME / "src"), *map(str, args)]


def shutdown():
    subprocess.run(user_command(DARLING, "shutdown"), timeout=25,
                   check=False, capture_output=True)


def dynamic_probe(report):
    probe = "/Volumes/SystemRoot" + str(PREPARED / "probe-dynamic")
    name = "/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate"
    r = subprocess.run(user_command(DARLING, "shell", "/bin/sh", "-c",
                       shlex.join([probe, name])), timeout=60, capture_output=True)
    markers = [b"DSYEV PASS " + symbol + b":" for symbol in
               (b"dsyev", b"dsyev_", b"dsyev$NEWLAPACK")]
    if r.returncode or not all(marker in r.stdout for marker in markers):
        raise ValueError("unprivileged dynamic provider probe failed")
    report["dynamic_provider_probe"] = "passed"


def math_probe(report):
    path = "/Volumes/SystemRoot" + str(MATH_PREPARED / "probe-tanpi")
    r = subprocess.run(user_command(DARLING, "shell", "/bin/sh", "-c", shlex.join([path])),
                       timeout=60, capture_output=True)
    report["math_probe_exit"] = r.returncode
    if r.returncode or not all(m in r.stdout for m in (b"XB17_TANPI_NUMERICAL_AND_ORIGINAL_MATH_OK",
                                                        b"XB17_SIMD_MATH_F4_NUMERICAL_OK")):
        raise ValueError("unprivileged libSystem tanpi direct probe failed")
    report["math_probe"] = "passed"
    report["simd_math_probe"] = "passed"


def direct_probe(report):
    probe = "/Volumes/SystemRoot" + str(PREPARED / "probe-direct")
    r = subprocess.run(user_command(DARLING, "shell", "/bin/sh", "-c", shlex.join([probe])),
                       timeout=60, capture_output=True)
    markers = (b"DSYEV_TWO_LEVEL_BINDING_OK", b"ORIGINAL_EXPORT_OK vDSP_vadd",
               b"ORIGINAL_EXPORT_OK vImageBuffer_Init", b"ORIGINAL_EXPORT_OK cblas_ddot$NEWLAPACK",
               b"FAIL_LOUD_EXPORT_PRESENT_NOT_IMPLEMENTED vImageDecodeVectorHalf",
               b"FAIL_LOUD_EXPORT_PRESENT_NOT_IMPLEMENTED vImageEncodeVectorHalf")
    if r.returncode or not all(m in r.stdout for m in markers):
        raise ValueError("unprivileged direct provider probe failed")
    report["direct_provider_probe"] = "passed"


def launch(bundle, report):
    stage = bundle.parent
    out = stage / "launch.json"
    if os.path.lexists(out):
        raise ValueError("stale launch report")
    report["actual_launch_attempted"] = True
    r = subprocess.run(user_command("xvfb-run", "-a", "-f", HOME / ".Xauthority",
                       "-s", "-screen 0 1024x768x24 -nolisten tcp",
                       "python3", "-m", "xcodebridge.app_launch", bundle, "--execute",
                       "--entry-only", "--bundle-developer-dir", "--probe-toolchain", "--compare-toolchains",
                       "--timeout", "60", "--output", out), timeout=300, capture_output=True)
    report["launcher_exit"] = r.returncode
    if not out.is_file() or out.is_symlink():
        raise ValueError("missing actual launch report")


def batch_after_launch(bundle, report):
    """Run lookup-only triage with both providers active; do not delay the GUI attempt."""
    out = bundle.parent / "batch-runtime.json"
    if os.path.lexists(out):
        raise ValueError("stale batch runtime report")
    try:
        r = subprocess.run(user_command("xvfb-run", "-a", "-f", HOME / ".Xauthority",
                           "-s", "-screen 0 1024x768x24 -nolisten tcp",
                           "python3", HOME / "scripts/xb17_batch_symbols.py", HOME / "comparison.json",
                           "--output", out), timeout=240, capture_output=True)
        report["batch_lookup_exit"] = r.returncode
    except subprocess.TimeoutExpired:
        report["batch_lookup_exit"] = "timeout"


def sudo_policy_status(returncode, message):
    """Recognize only a denial naming our dedicated account, never a generic error."""
    text = message.decode("utf-8", "replace")
    if b"NOPASSWD" in message:
        return "not_denied"
    if returncode == 0:
        # Some sudo policies list an explicit negation as a successful
        # listing. Accept ONLY a single deny-all command, no other grants.
        heading = re.search(r"(?m)^User xb16ci may run the following commands on [^\r\n]+:\s*$", text)
        if heading:
            rules = text[heading.end():].strip()
            if re.fullmatch(r"\(ALL(?:\s*:\s*ALL)?\)\s+(?:PASSWD:\s*)?!ALL", rules):
                return "deny_all_listing"
        return "not_denied"
    if returncode != 1:
        return "not_denied"
    # sudo and sudo-rs use different denial wording. Unknown error output
    # (configuration, PAM, unsupported flags, etc.) must remain fail-closed.
    forms = (
        r"(?im)^(?:sudo(?:-rs)?:\s*)?(?:Sorry, user |User )?xb16ci is not allowed to run sudo on [^\r\n]+\.\s*$",
        r"(?im)^(?:sudo(?:-rs)?:\s*)?(?:Sorry, user |User )?xb16ci may not run sudo on [^\r\n]+\.\s*$",
        r"(?im)^(?:sudo(?:-rs)?:\s*)?(?:User )?xb16ci is not in the sudoers file\.\s*$",
        r"(?im)^(?:sudo(?:-rs)?:\s*)?(?:User )?xb16ci is not in the sudoers file\.\s+This incident will be reported\.\s*$",
    )
    if any(re.fullmatch(p, text.strip()) for p in forms):
        return "explicit_denial"
    return "unrecognized_denial"


def guard(report):
    import pwd  # POSIX-only orchestration, unit tests remain importable on Windows
    if (os.geteuid() != 0 or os.environ.get("GITHUB_ACTIONS") != "true"
            or os.environ.get("RUNNER_ENVIRONMENT") != "github-hosted"
            or os.environ.get("XB17_DISPOSABLE_PROVIDER_TEST") != "1"):
        raise ValueError("only explicitly enabled root orchestration on a disposable runner")
    if os.path.lexists("/etc/sudoers.d/xb17-ci"):
        raise ValueError("temporary provider-test sudoers entry still exists")
    account = pwd.getpwnam("xb16ci")
    if account.pw_uid == 0 or set(os.getgrouplist("xb16ci", account.pw_gid)) != {account.pw_gid}:
        raise ValueError("guest must have only its own unprivileged primary group")
    if account.pw_gid == 0:
        raise ValueError("guest primary group must be unprivileged")
    report["guest_private_group_only"] = True
    check = subprocess.run(["sudo", "-n", "-l", "-U", "xb16ci"], capture_output=True,
                           env={**os.environ, "LC_ALL": "C"}, timeout=10)
    status = sudo_policy_status(check.returncode, check.stdout + check.stderr)
    report["sudo_policy_exit"] = check.returncode
    report["sudo_policy_status"] = status
    if status not in ("explicit_denial", "deny_all_listing"):
        raise ValueError("guest sudo denial was not established")
    # Query one concrete harmless command, never execute it as root.
    # For a deny-all listing, additionally verify the policy query denies it.
    query = subprocess.run(["sudo", "-n", "-l", "-U", "xb16ci", "/usr/bin/id"],
                           capture_output=True, env={**os.environ, "LC_ALL": "C"}, timeout=10)
    report["sudo_id_policy_exit"] = query.returncode
    if query.returncode != 1:
        raise ValueError("guest sudo command denial was not established")
    query_text = (query.stdout + query.stderr).decode("utf-8", "replace").strip()
    named = sudo_policy_status(query.returncode, query.stdout + query.stderr) == "explicit_denial"
    command_denial = re.fullmatch(
        r"(?:sudo(?:-rs)?: ?)?(?:Sorry, user |User )xb16ci is not allowed to execute "
        r"[^\r\n]*?/usr/bin/id[^\r\n]*? on [^\r\n]+\.", query_text, re.IGNORECASE)
    # Some sudo implementations return 1 with no output for command-list
    # denials; this is accepted only after the full policy was verified.
    if not (named or command_denial or not query_text):
        raise ValueError("unrecognized guest sudo command denial")
    report["sudo_id_policy"] = "denied"


def actual_bundle(path):
    if os.environ.get("XB17_ACTUAL_OVERLAY_LAUNCH") != "1":
        raise ValueError("actual overlay launch requires separate opt-in")
    b = path.resolve(strict=True)
    if (b != path.absolute() or b.parent.parent != HOME or
            not b.parent.name.startswith("xb17.") or
            not b.name.startswith("Xcode") or b.suffix != ".app" or not b.is_dir()):
        raise ValueError("bundle must be in the fresh WSL2 transfer stage")
    return b


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bundle", type=Path, help="explicit actual launch; otherwise verify only")
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    report = {"provider_installed": False, "provider_restored": False,
              "direct_provider_probe": "not_run", "dynamic_provider_probe": "not_run", "actual_launch_attempted": False,
              "vimage_implemented": False, "runtime_verified": False,
              "math_provider": {"provider_installed": False, "provider_restored": False},
              "math_probe": "not_run"}
    def interrupted(signum, frame):
        raise InterruptedError("disposable overlay interrupted")
    for sig in (signal.SIGINT, signal.SIGTERM):
        signal.signal(sig, interrupted)
    try:
        guard(report)
        bundle = actual_bundle(args.bundle) if args.bundle else None
        stock = PROVIDER.resolve(strict=True)
        if not stock.is_relative_to(ROOT.resolve()) or not stock.is_file():
            raise ValueError("unexpected provider path")
        expected, files = load_prepared(PREPARED)
        math_stock = MATH_PROVIDER.resolve(strict=True)
        if not math_stock.is_relative_to(ROOT.resolve()) or math_stock.parent != MATH_ALIAS.parent:
            raise ValueError("unexpected math provider path")
        math_expected, math_files = load_prepared(MATH_PREPARED, MATH_NAMES)
        shutdown()
        with activated(math_stock, MATH_ALIAS, math_expected, math_files, report["math_provider"]):
            with activated(stock, ALIAS, expected, files, report):
                try:
                    math_probe(report)
                    dynamic_probe(report)
                    direct_probe(report)
                    if bundle:
                        launch(bundle, report)
                        batch_after_launch(bundle, report)
                finally:
                    shutdown()
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        report["error"] = str(exc)[:256]
    finally:
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(report))
    return int("error" in report or not report["provider_restored"]
               or not report["math_provider"]["provider_restored"])


if __name__ == "__main__":
    raise SystemExit(main())
