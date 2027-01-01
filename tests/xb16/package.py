"""Finish the project-owned editor bundle and check its Mach-O dependency."""
import hashlib
import json
from pathlib import Path
import plistlib
import sys

from xcodebridge.bundle_analysis import analyze_bundle
from xcodebridge.app_preflight import preflight
from xcodebridge.launch_inventory import summarize, chained_symbol_inventory
from xcodebridge.macho import parse_file
from xcodebridge.dependencies import analyze_files

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "xb11/cross"))
from xb15_lsp import MEMBER, SOURCE, completion_input

KIT = "XB16Kit.framework/XB16Kit"


def check_dependency(report):
    if report["status"] != "complete" or report["summary"]["images_parsed"] != 2:
        raise ValueError("expected exactly two parsed images in XB16Editor.app")
    refs = report["framework_dependency_inventory"]["references"]
    for edge in refs:
        if (edge["source_image"] == "Contents/MacOS/XB16Editor"
                and edge["dependency"] == "@rpath/" + KIT
                and edge["target_image"] == "Contents/Frameworks/" + KIT
                and edge["resolution"] == "resolved_exact"):
            return edge
    raise ValueError(f"missing exact XB16Kit dependency in {refs!r}")


def resources(contents, report):
    files = contents / "Resources"
    files.mkdir(exist_ok=True)
    info = {"CFBundleIdentifier": "org.xcodebridge.XB16Editor", "CFBundleName": "XB16Editor",
            "CFBundleExecutable": "XB16Editor", "CFBundlePackageType": "APPL",
            "CFBundleVersion": "1"}
    (contents / "Info.plist").write_bytes(plistlib.dumps(info))
    source = SOURCE.read_bytes()
    draft, _ = completion_input(source.decode("ascii"))
    (files / "Draft.swift").write_bytes(draft.encode("ascii"))
    (files / "Expected.swift").write_bytes(source)
    member = report.get("completed_member")
    ready = (report.get("status") == "passed" and member == MEMBER
             and report.get("source_sha256") == hashlib.sha256(source).hexdigest())
    # A failed completion leaves an empty resource. Never substitute the expected
    # member or prevent the independent compiler and AppKit jobs from running.
    (files / "Completion.txt").write_bytes(member.encode("ascii") if ready else b"")
    return ready


def package(host):
    bundle = host / "XB16Editor.app"
    ready = resources(bundle / "Contents", json.loads((host / "xb15-lsp.json").read_text()))
    analysis = analyze_bundle(bundle)
    images = [{"kind": image["file_type"], "cpu_type": image["cpu_type"],
               "subtype": hex(image["cpu_subtype"] & 0xffffffff)}
              for image in analysis["dependency_analysis"]["images"]]
    print("XB16 Mach-O images", images, flush=True)
    dependency = check_dependency(analysis)
    inventory = summarize(analyze_files([bundle / 'Contents/MacOS/XB16Editor',
                                         bundle / 'Contents/Frameworks' / KIT]))
    if inventory['parse_errors'] or not any(
            row['dependency'] == '@rpath/' + KIT and row['category'] == 'explicit_input_match'
            for row in inventory['dependencies']):
        raise ValueError('XB16 launch inventory did not confirm the fixture framework')
    (host / 'xb16-launch-inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
    print('XB16 launch inventory', json.dumps(inventory), flush=True)
    executable = bundle / 'Contents/MacOS/XB16Editor'
    kit = bundle / 'Contents/Frameworks' / KIT
    symbols = chained_symbol_inventory(executable, {'@rpath/' + KIT: parse_file(kit)})
    if not symbols['slices'] or symbols['runtime_verified']:
        raise ValueError('invalid static symbol inventory')
    (host / 'xb16-chained-symbols.json').write_text(json.dumps(symbols, indent=2) + '\n')
    print('XB16 chained symbols', json.dumps(symbols), flush=True)
    startup = preflight(bundle)
    if startup["binary_count"] != 2 or startup["inventory"]["parse_errors"]:
        raise ValueError("app preflight did not discover both fixture images")
    (host / "xb16-app-preflight.json").write_text(json.dumps(startup, indent=2) + "\n")
    print("XB16 app preflight", json.dumps(startup), flush=True)
    result = {"completion_ready": ready, "dependency": dependency, "images": images}
    (host / "xb16-bundle.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    package(Path(sys.argv[1]))
