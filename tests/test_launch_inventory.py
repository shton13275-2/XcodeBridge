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


    def test_chained_diagnostic_preserves_missing_symbol(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        from xcodebridge.launch_inventory import chained_symbol_inventory

        parsed = SimpleNamespace(slices=[SimpleNamespace(image=object())])
        missing = {"symbol_name": "_missing", "status": "symbol_not_found",
                   "resolved": False}
        with patch("xcodebridge.launch_inventory.parse_file", return_value=parsed), \
             patch("xcodebridge.launch_inventory.resolve_chained_import_bindings",
                   return_value=[missing]):
            result = chained_symbol_inventory("fixture", {})
        self.assertFalse(result["runtime_verified"])
        self.assertEqual(result["slices"][0]["import_count"], 1)
        self.assertEqual(result["slices"][0]["counts"], {"symbol_not_found": 1})
        self.assertEqual(result["slices"][0]["imports"], [missing])
