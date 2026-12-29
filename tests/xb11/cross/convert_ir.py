"""Retarget the named x86_64 Swift smoke fixtures. No generic ABI conversion."""
import re
import sys
from pathlib import Path

SECTIONS = {
    "swift5_entry": "__TEXT,__swift5_entry",
    "swift5_typeref": "__TEXT,__swift5_typeref",
    ".swift1_autolink_entries": "__TEXT,__xb_autolink",
    "llvm.metadata": "llvm.metadata",
}


def convert(ir):
    if re.findall(r'^target triple = "([^"]+)"', ir, re.M) != ["x86_64-unknown-linux-gnu"]:
        raise ValueError("expected one x86_64 Linux module")
    if not re.search(r'^@_swift1_autolink_entries = private constant \[0 x i8\] zeroinitializer,', ir, re.M):
        raise ValueError("nonempty or unknown autolink directives")
    if not re.search(r'^define .*@main\(', ir, re.M):
        raise ValueError("missing Swift main")
    def remap(match):
        name = match.group(1)
        if name not in SECTIONS:
            raise ValueError(f"unsupported IR section: {name}")
        return f'section "{SECTIONS[name]}"'
    return re.sub(r'\bsection "([^"]+)"', remap, ir)


if __name__ == "__main__":
    Path(sys.argv[2]).write_text(convert(Path(sys.argv[1]).read_text()))
