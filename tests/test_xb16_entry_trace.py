import tempfile
import unittest

from scripts.xb16_compare_xcode import compare


def image(path, *loads):
    return {"path": path, "load_commands": [
        {"kind": kind, "path": dep} for kind, dep in loads]}


class EntryTraceTests(unittest.TestCase):
    def test_inherited_paths_cycles_and_optional_edges(self):
        strong = "LC_LOAD_DYLIB"
        main = image("Contents/MacOS/Xcode",
                     ("LC_RPATH", "@executable_path/../Frameworks"),
                     (strong, "@rpath/A.framework/Versions/A/A"),
                     ("LC_LOAD_WEAK_DYLIB", "/System/optional"))
        a = image("Contents/Frameworks/A.framework/A",
                  ("LC_REEXPORT_DYLIB", "@rpath/B"),
                  (strong, "@loader_path/../../../B"))
        a["real_path"] = "Contents/Frameworks/A.framework/Versions/A/A"
        b = image("Contents/Frameworks/B", (strong, "@executable_path/Xcode"),
                  (strong, "/usr/lib/missing"), (strong, "@rpath/unknown"))
        unused = image("Unused", (strong, "/System/unused"))
        with tempfile.TemporaryDirectory() as root:
            trace = compare({"entry": main["path"], "images": [main, a, b, unused],
                             "xcode_version": "fixture"}, root)["entry_trace"]
        chain = [x["path"] for x in (main, a, b)]
        self.assertEqual(trace["missing_chains"], {"/usr/lib/missing": chain + ["/usr/lib/missing"]})
        self.assertEqual(trace["unresolved"], [chain + ["@rpath/unknown"]])
        self.assertEqual(trace["visited"], sorted(chain))
