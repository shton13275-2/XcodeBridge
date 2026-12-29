"""Keep a strict guest-compiler verdict separate from host-produced Mach-O runs."""
import argparse
import json
from pathlib import Path

def passed(mode, report):
    if mode == "guest":
        return (report["status"] == "passed" and report["compiler"]["status"] == "passed"
                and all(report["fixtures"][key]["status"] == "passed" for key in ("basic", "foundation")))
    if mode == "appkit":
        return (report["status"] == "passed" and report["marker_and_exit_passed"] is True
                and report["x11"]["viewable"] is True)
    raise ValueError(mode)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=["guest", "appkit"])
    parser.add_argument("reports", type=Path)
    args = parser.parse_args()
    name = "swift-observation.json" if args.mode == "guest" else "appkit.json"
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
