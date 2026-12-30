import unittest
from xcodebridge.launch_inventory import summarize


class LaunchInventoryTests(unittest.TestCase):
    def test_classification(self):
        report = summarize({"files": [{"status": "error"}], "dependencies": [
            {"resolution": "resolved_exact", "dependency": "@rpath/A"},
            {"resolution": "system_dependency", "dependency": "/usr/lib/B"},
            {"resolution": "requires_dyld_context", "dependency": "@executable_path/C"},
            {"resolution": "unresolved", "dependency": "/other/D"},
        ]})
        self.assertFalse(report["runtime_verified"])
        self.assertEqual(len(report["parse_errors"]), 1)
        self.assertEqual(report["counts"], {
            "explicit_input_match": 1, "system_runtime_unverified": 1,
            "relative_dependency_unresolved": 1, "other_dependency_unresolved": 1})
