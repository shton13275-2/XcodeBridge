"""Keep a strict guest-compiler verdict separate from host-produced Mach-O runs."""
import argparse
import hashlib
import json
from pathlib import Path


def xb15_checks(source_sha, macho_sha, lsp, lldb, linux, wsl2):
    def debug_ok(result, required):
        return (result["status"] == "passed" and result["exit_code"] == 0
                and all(result["checks"][key] is True for key in required))

    def runtime_ok(result):
        return (result["status"] == "passed" and result["macho_sha256"] == macho_sha
                and result["marker_and_exit_passed"] is True and result["exit_code"] == 0
                and result["timed_out"] is False and "XB15_SWIFT_OK" in result["stdout"].splitlines())

    return {
        "same_source": lsp["source_sha256"] == source_sha == lldb["source_sha256"],
        "completion": (lsp["status"] == "passed" and lsp["completion_advertised"] is True
                       and lsp["completed_member"] == "xb15Member" and lsp["shutdown"] is True
                       and lsp["exit_code"] == 0 and any(n > 0 for n in lsp["item_counts"])),
        "native_debug": debug_ok(lldb["native_debug"], ("stopped", "variable", "marker", "exited")),
        "macho_static": (lldb["macho_sha256"] == macho_sha
                         and debug_ok(lldb["macho_static"], ("main_symbol", "resolved_breakpoint"))),
        "linux_runtime": runtime_ok(linux),
        "wsl2_runtime": runtime_ok(wsl2),
    }


def verify_xb15(reports):
    host = reports / "host"
    try:
        checks = xb15_checks(
            hashlib.sha256(Path(__file__).with_name("xb15.swift").read_bytes()).hexdigest(),
            hashlib.sha256((host / "swift-xb15").read_bytes()).hexdigest(),
            json.loads((host / "xb15-lsp.json").read_text()),
            json.loads((host / "xb15-lldb.json").read_text()),
            json.loads((reports / "xb11-linux-observations/xb15-runtime.json").read_text()),
            json.loads((reports / "xb11-wsl2-observations/xb15-runtime.json").read_text()))
    except (OSError, KeyError, TypeError, ValueError, AttributeError) as exc:
        print(f"::error::Missing or invalid XB15 evidence: {exc}")
        return 1
    for check, ok in checks.items():
        print(f"XB15 {check} passed" if ok else f"::error::XB15 {check} failed")
    return 0 if all(checks.values()) else 1


def passed(mode, report):
    if mode == "guest":
        return (report["status"] == "passed" and report["compiler"]["status"] == "passed"
                and all(report["fixtures"][key]["status"] == "passed" for key in ("basic", "foundation")))
    if mode == "appkit":
        return (report["status"] == "passed" and report["marker_and_exit_passed"] is True
                and report["x11"]["viewable"] is True)
    if mode == "xb16":
        return (passed("appkit", report) and report["exit_code"] == 0
                and report["timed_out"] is False
                and [s for s in report["stdout"].splitlines() if s.startswith("XB16_")]
                == ["XB16_BUNDLE_OK", "XB16_EDIT_OK", "XB16_EDITOR_OK"])
    if mode == "xb16-live":
        return (report["status"] == "passed" and report["revision1"]["member"] == "xb15Member"
                and report["revision2"]["member"] == "xb16LiveMember"
                and all(report[key]["count"] > 0 for key in ("revision1", "revision2"))
                and report["lsp_shutdown"] is True and report["compiler"]["exit_code"] == 0
                and len(report["edited_sha256"]) == len(report["macho_sha256"]) == 64
                and report["runtime"]["exit_code"] == 0 and report["runtime"]["timed_out"] is False
                and "XB15_SWIFT_OK" in report["runtime"]["stdout"].splitlines()
                and report["editor_exit"] == 0 and report["editor_stdout"].splitlines()
                == ["XB16_LIVE_EDIT_OK", "XB16_LIVE_BUILD_OK"])
    if mode == "xb16-xpc":
        return (report["status"] == "passed" and report["exit_code"] == 0
                and report["timed_out"] is False and report["marker_and_exit_passed"] is True
                and report["stdout"].splitlines()
                == ["XB16_XPC_DICTIONARY_OK", "XB16_XPC_REPLY_OK"])
    raise ValueError(mode)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=["guest", "appkit", "xb15", "xb16", "xb16-live", "xb16-xpc"])
    parser.add_argument("reports", type=Path)
    args = parser.parse_args()
    if args.mode == "xb15":
        return verify_xb15(args.reports)
    name = {"guest": "swift-observation.json", "appkit": "appkit.json",
            "xb16": "xb16-editor.json", "xb16-live": "xb16-live.json",
            "xb16-xpc": "xb16-xpc.json"}[args.mode]
    ok = True
    for host in ("linux", "wsl2"):
        path = args.reports / f"xb11-{host}-observations" / name
        try:
            report = json.loads(path.read_text())
            print(host, json.dumps(report, indent=2))
            if not passed(args.mode, report):
                print(f"::error::{host} {args.mode} check failed. See {name}")
                ok = False
        except (OSError, KeyError, TypeError, ValueError) as exc:
            print(f"::error::{host} invalid or missing {name}: {exc}")
            ok = False
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
