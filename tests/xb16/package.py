"""Finish the project-owned editor bundle and check its Mach-O dependency."""
import hashlib
import json
from pathlib import Path
import plistlib
import sys

from xcodebridge.bundle_analysis import analyze_bundle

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
    result = {"completion_ready": ready, "dependency": dependency, "images": images}
    (host / "xb16-bundle.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    package(Path(sys.argv[1]))
