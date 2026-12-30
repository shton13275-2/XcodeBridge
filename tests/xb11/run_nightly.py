"""Independent reports for the guest compiler, host-built Swift and AppKit."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "scripts"))
import xb11_swift_probe as guest

SWIFT = {"swift-basic": "XCODEBRIDGE_XB11_SWIFT_OK",
         "swift-characters": "XB11_DIGITS_OK", "swift-bridge": "XB11_BRIDGE_OK"}
DARLING = "/opt/darling/bin/darling"
DARLING_CLT = "/Library/Developer/DarlingCLT"
TOOLS = {"swift", "swiftc", "swift-driver", "swift-frontend", "xcrun", "ld"}


def inventory(root):
    found = []
    module_files = 0
    for folder, _, files in os.walk(root, followlinks=False):
        for name in files:
            if name in TOOLS:
                path = Path(folder) / name
                found.append("/" + str(path.relative_to(root)))
            if name.endswith((".swiftmodule", ".swiftinterface")):
                module_files += 1
    return {"tools": sorted(found), "swift_module_files": module_files}


def framework_inventory(root):
    names = {"Combine", "SwiftUI", "SwiftUICore", "OpenSwiftUI", "OpenCombine",
             "AttributeGraph", "OpenAttributeGraph", "Metal", "WebKit"}
    # XB16-3: candidate Xcode-related frameworks, not a verified dependency list.
    names.update({"DVTFoundation", "DVTKit", "IDEFoundation", "IDEKit",
                  "CoreAnimation", "QuartzCore", "CoreGraphics", "SourceKit",
                  "CoreSimulator", "MobileDevice"})
    found = {name: [] for name in sorted(names)}
    for folder, dirs, files in os.walk(root, followlinks=False):
        for entry in dirs + files:
            for name in names:
                if entry in {name + ".framework", name + ".swiftmodule",
                             "lib" + name + ".dylib", name + ".dylib"}:
                    found[name].append("/" + str((Path(folder) / entry).relative_to(root)))
    return {"status": "inventory_only", "frameworks": {
        name: sorted(paths) for name, paths in found.items()}}


def framework_binaries(root, scan):
    # Inspect actual runtime files, not SDK directories or framework names alone.
    report = {}
    for name, paths in scan["frameworks"].items():
        entries = []
        for path in paths:
            if not path.startswith("/System/") or not path.endswith(".framework"):
                continue
            bundle = root / path.lstrip("/")
            for relative in (name, "Versions/Current/" + name, "Versions/A/" + name):
                candidate = bundle / relative
                try:
                    resolved = candidate.resolve(strict=True)
                    if not resolved.is_relative_to(root.resolve()) or not resolved.is_file():
                        continue
                    with resolved.open("rb") as stream:
                        magic = stream.read(4).hex()
                    entries.append({"path": path + "/" + relative,
                                    "size": resolved.stat().st_size, "magic": magic})
                except OSError:
                    continue
        report[name] = entries
    return {"status": "binary_inventory_only", "binaries": report}


def observe_window(stop, evidence, screenshot, title):
    # Only inspect the isolated virtual display owned by this job.
    while not stop.wait(0.2):
        try:
            tree = subprocess.run(["xwininfo", "-root", "-tree"], capture_output=True,
                                  text=True, errors="replace", timeout=3, check=True)
            match = re.search(rf'^\s*(0x[0-9a-fA-F]+) "{re.escape(title)}"', tree.stdout, re.M)
            if match:
                info = subprocess.run(["xwininfo", "-id", match[1]], capture_output=True,
                                      text=True, timeout=3, check=True)
                evidence["window_id"] = match[1]
                if "Map State: IsViewable" in info.stdout:
                    evidence["viewable"] = True
                    evidence["window_info"] = info.stdout
                    # Capture only the test window on this private virtual display.
                    if not stop.wait(0.35):
                        subprocess.run(["import", "-silent", "-window", match[1], str(screenshot)],
                                       capture_output=True, timeout=4, check=True)
                        evidence["screenshot"] = screenshot.name
                    return
        except (OSError, subprocess.SubprocessError) as error:
            evidence["observer_error"] = str(error)


def run_fixture(source, marker, screenshot=None, *, bundle=None, title="XcodeBridge-XB12"):
    gui = screenshot is not None
    if not guest.macho_executable(source):
        return {"status": "invalid_macho"}
    with tempfile.TemporaryDirectory(prefix="xb11-exec-") as tmp:
        if bundle is None:
            binary = Path(tmp) / source.name
            shutil.copyfile(source, binary)
        else:
            copy = shutil.copytree(bundle, Path(tmp) / bundle.name)
            binary = copy / source.relative_to(bundle)
        binary.chmod(0o755)
        stop = threading.Event()
        evidence = {"viewable": False}
        if gui:
            observer = threading.Thread(target=observe_window, args=(stop, evidence, screenshot, title),
                                        daemon=True)
            observer.start()
        try:
            result = guest.command(DARLING, ["/Volumes/SystemRoot" + str(binary)])
        finally:
            if gui:
                stop.set()
                observer.join(7)
        success = guest.marker_passed(result, marker)
        result["marker_and_exit_passed"] = success
        if gui:
            result["x11"] = evidence
            success = success and evidence["viewable"]
        result["status"] = "passed" if success else "failed"
        return result


def write_report(directory, name, report):
    text = json.dumps(report, indent=2, ensure_ascii=True)
    (directory / name).write_text(text + "\n", encoding="utf-8")
    print(name, text, flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("fixtures", type=Path)
    parser.add_argument("results", type=Path)
    args = parser.parse_args()
    args.results.mkdir(parents=True, exist_ok=True)
    try:
        scan = inventory(Path("/opt/darling/libexec/darling"))
        development = {}
        for name in ("lldb", "sourcekit-lsp", "swift-frontend"):
            development[name] = guest.command(DARLING, ["/usr/bin/which", name])
        development["lldb_version"] = guest.command(DARLING, ["/usr/bin/lldb", "--version"])
        development["lldb_clt_version"] = guest.command(DARLING, ["/usr/bin/env", "DEVELOPER_DIR=" + DARLING_CLT, "/usr/bin/lldb", "--version"])
        write_report(args.results, "xb15-guest-tools.json", development)
        scan["startup"] = guest.command(DARLING, ["uname", "-s"])
        for name in ("ld", "swiftc"):
            scan["find_" + name] = guest.command(DARLING, [
                "/usr/bin/env", "DEVELOPER_DIR=" + DARLING_CLT, DARLING_CLT + "/usr/bin/xcrun",
                "--find", name])
        scan["darling_clt_version"] = guest.command(DARLING, [
            "/usr/bin/env", "DEVELOPER_DIR=" + DARLING_CLT, "/usr/bin/swiftc", "--version"])
        write_report(args.results, "nightly-tools.json", scan)
        root = Path("/opt/darling/libexec/darling")
        frameworks = framework_inventory(root)
        write_report(args.results, "xb13-framework-inventory.json", frameworks)
        write_report(args.results, "xb13-framework-binaries.json", framework_binaries(root, frameworks))
        native = guest.probe(DARLING, HERE)
        native["status"] = "passed" if guest.all_passed(native) else "not_passed"
        write_report(args.results, "swift-observation.json", native)
        probes = {}
        for name, marker in SWIFT.items():
            probes[name] = run_fixture(args.fixtures / name, marker)
            write_report(args.results, name + ".json", probes[name])
        target = args.fixtures / "swift-xb15"
        runtime = run_fixture(target, "XB15_SWIFT_OK")
        runtime["macho_sha256"] = hashlib.sha256(target.read_bytes()).hexdigest()
        write_report(args.results, "xb15-runtime.json", runtime)
        appkit = run_fixture(args.fixtures / "window", "XB12_APPKIT_OK", args.results / "appkit-window.png")
        write_report(args.results, "appkit.json", appkit)
        bundle = args.fixtures / "XB16Editor.app"
        editor = run_fixture(bundle / "Contents/MacOS/XB16Editor", "XB16_EDITOR_OK",
                             args.results / "xb16-editor.png", bundle=bundle, title="XcodeBridge-XB16")
        write_report(args.results, "xb16-editor.json", editor)
        xpc = run_fixture(args.fixtures / "xb16-xpc", "XB16_XPC_REPLY_OK")
        write_report(args.results, "xb16-xpc.json", xpc)
        loads = {}
        for name in ("Combine", "SwiftUI", "SwiftUICore", "AttributeGraph", "Metal", "WebKit"):
            loads[name] = run_fixture(args.fixtures / ("load-" + name), "XB13_LOAD_OK")
        write_report(args.results, "xb13-framework-loads.json", loads)
        write_report(args.results, "xb14-metal-device.json",
                     run_fixture(args.fixtures / "metal-device", "XB14_METAL_DEVICE_OK"))
        write_report(args.results, "xb14-webkit-config.json",
                     run_fixture(args.fixtures / "webkit-config", "XB14_WEBKIT_CONFIG_OK"))
        write_report(args.results, "xb14-metal-buffer.json",
                     run_fixture(args.fixtures / "metal-buffer", "XB14_METAL_BUFFER_OK"))
        write_report(args.results, "xb16-quartz-layer.json",
                     run_fixture(args.fixtures / "quartz-layer", "XB16_QUARTZ_LAYER_OK"))
        write_report(args.results, "xb16-cg-bitmap.json",
                     run_fixture(args.fixtures / "cg-bitmap", "XB16_CG_BITMAP_OK"))
        write_report(args.results, "xb16-swiftui-symbol.json",
                     run_fixture(args.fixtures / "swiftui-symbol", "XB16_SWIFTUI_TEXT_SYMBOL_OK"))
        write_report(args.results, "xb16-swiftui-metadata.json",
                     run_fixture(args.fixtures / "swiftui-metadata", "XB16_SWIFTUI_METADATA_OK"))
        write_report(args.results, "xb16-swiftui-layout.json",
                     run_fixture(args.fixtures / "swiftui-layout", "XB16_SWIFTUI_LAYOUT_OK"))
        write_report(args.results, "xb16-swiftui-init-symbol.json",
                     run_fixture(args.fixtures / "swiftui-init-symbol", "XB16_SWIFTUI_INIT_SYMBOL_OK"))
        write_report(args.results, "xb16-swiftui-text.json",
                     run_fixture(args.fixtures / "swift-text", "XB16_SWIFTUI_TEXT_OK"))
        # The other required checks consume their own reports in separate jobs.
        return 0 if all(p["status"] == "passed" for p in probes.values()) else 1
    finally:
        subprocess.run(["timeout", "20", DARLING, "shutdown"], check=False)


if __name__ == "__main__":
    raise SystemExit(main())
