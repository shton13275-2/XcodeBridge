"""Collect bounded native Xcode process/toolchain and public acquisition observations."""
import argparse
import json
import os
from pathlib import Path
import platform
import plistlib
import subprocess
import sys
from urllib.error import HTTPError, URLError
from urllib.request import Request, build_opener

from xcodebridge.app_preflight import preflight
from xcodebridge.xcode_setup import AppleRedirect, apple_url, inspect_bundle

UNIVERSAL_URL = ("https://developer.apple.com/services-account/download?"
                 "path=%2FDeveloper_Tools%2FXcode_26.6%2FXcode_26.6_Universal.xip")


def probe_archive_endpoint(url=UNIVERSAL_URL):
    """Read only the four-byte archive magic, never save an archive or use credentials."""
    try:
        apple_url(url)
        request = Request(url, headers={"Range": "bytes=0-3", "Accept-Encoding": "identity"})
        with build_opener(AppleRedirect()).open(request, timeout=20) as response:
            apple_url(response.geturl())
            return {"status": "xar_header_observed" if response.read(4) == b"xar!" else "non_xar_response",
                    "http_status": response.status, "full_archive_verified": False}
    except HTTPError as error:
        error.close()
        return {"status": "http_error", "http_status": error.code, "full_archive_verified": False}
    except ValueError:
        return {"status": "url_or_redirect_rejected", "full_archive_verified": False}
    except (URLError, OSError):
        return {"status": "network_error", "full_archive_verified": False}


def native_toolchain(bundle, developer):
    env = dict(os.environ, DEVELOPER_DIR=str(developer))
    results = {}
    for name in ("swiftc", "xcodebuild", "xcrun"):
        try:
            run = subprocess.run(["/usr/bin/xcrun", "--find", name], env=env,
                                 capture_output=True, text=True, timeout=15)
            item = {"exit_code": run.returncode}
            if run.returncode == 0 and run.stdout.strip():
                path = Path(run.stdout.strip()).resolve()
                item.update(status="found", inside_bundle=path.is_relative_to(bundle))
                if path.is_relative_to(bundle):
                    item["relative_path"] = str(path.relative_to(bundle))
            else:
                item.update(status="not_found")
        except subprocess.TimeoutExpired:
            item = {"status": "timeout", "exit_code": None}
        except OSError:
            item = {"status": "launcher_error", "exit_code": None}
        results[name] = item
    return results


def native_clt_comparison(developer):
    """Observe installed Apple CLT separately; never install or change selection."""
    clt = Path("/Library/Developer/CommandLineTools")
    routes = {}
    for name, root in (("xcode", developer), ("apple_clt", clt)):
        route = {"present": root.is_dir(), "tools": {}}
        if route["present"]:
            env = dict(os.environ, DEVELOPER_DIR=str(root))
            for tool in ("swiftc", "clang", "xcodebuild"):
                try:
                    result = subprocess.run(["/usr/bin/xcrun", "--find", tool], env=env,
                                            capture_output=True, text=True, timeout=10)
                    path = Path(result.stdout.strip())
                    inside = (result.returncode == 0 and len(result.stdout.strip().splitlines()) == 1
                              and path.is_absolute() and path.resolve().is_relative_to(root.resolve()))
                    route["tools"][tool] = {"exit_code": result.returncode, "inside_selected_developer": inside}
                except (OSError, subprocess.TimeoutExpired):
                    route["tools"][tool] = {"exit_code": None, "inside_selected_developer": False}
        routes[name] = route
    return routes


def observe_native(entry, developer, seconds=12):
    """Observe the actual executable only; no screenshot, raw log, or UI claim."""
    report = {"status": "launch_error", "process_started": False, "window_verified": False,
              "observation_seconds": seconds}
    try:
        proc = subprocess.Popen([str(entry)], env=dict(os.environ, DEVELOPER_DIR=str(developer)),
                                stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL, start_new_session=True)
    except OSError as error:
        return dict(report, errno=error.errno)
    report["process_started"] = True
    try:
        report.update(status="exited_during_observation", exit_code=proc.wait(timeout=seconds))
    except subprocess.TimeoutExpired:
        report.update(status="running_at_deadline", exit_code=None)
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)
        report["cleanup_exit_code"] = proc.returncode
    return report


def collect(developer, execute=False):
    developer = Path(developer).resolve(strict=True)
    bundle = developer.parent.parent
    if developer != (bundle / "Contents/Developer").resolve(strict=True):
        raise ValueError("expected a selected Xcode Contents/Developer directory")
    info = inspect_bundle(bundle)
    entry = bundle / info["entry"]
    with (bundle / "Contents/version.plist").open("rb") as stream:
        build = plistlib.load(stream).get("ProductBuildVersion")
    scan = preflight(bundle, entry_only=True)
    report = {"scope": "macos_native_reference_only", "host_architecture": platform.machine(),
              "version": info["version"], "build": build, "entry": info["entry"],
              "entry_x86_64": scan["entry_x86_64_executable"],
              "entry_parse_errors": len(scan["inventory"]["parse_errors"]),
              "native_toolchain": native_toolchain(bundle, developer),
              "native_clt_comparison": native_clt_comparison(developer),
              "official_account_endpoint": probe_archive_endpoint(),
              "native_process": {"status": "not_requested", "window_verified": False},
              "xcode_executed_on_wsl2": False, "archive_downloaded": False}
    if execute:
        report["native_process"] = observe_native(entry, developer)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--developer-dir", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--observe-launch", action="store_true")
    args = parser.parse_args()
    if sys.platform != "darwin":
        parser.error("native reference requires macOS")
    try:
        report = collect(args.developer_dir, args.observe_launch)
    except (OSError, ValueError, plistlib.InvalidFileException, subprocess.SubprocessError) as error:
        # Emit outcome without raw filesystem paths or process output.
        report = {"scope": "macos_native_reference_only", "status": "observation_error",
                  "error_type": type(error).__name__, "xcode_executed_on_wsl2": False}
    args.output.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()

