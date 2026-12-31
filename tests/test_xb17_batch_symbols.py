import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock

from scripts import xb17_batch_symbols as batch
from scripts.xb16_compare_xcode import provider_aliases
from scripts.xb16_runtime_symbols import classify


class BatchTests(unittest.TestCase):
    def test_import_census_dedup_and_weak(self):
        dep = batch.COREGRAPHICS
        other = "/usr/lib/CoreGraphics.dylib"
        def image(name, real, paths):
            return {"path": name, "real_path": real, "analysis_status": "x86_64",
                    "load_commands": [{"kind": "LC_LOAD_DYLIB", "path": p} for p in paths]}
        images = [image("A", "realA", [dep]), image("AliasA", "realA", [dep]),
                  image("B", "realB", [dep]), image("C", "realC", [dep, other])]
        def inspect(path):
            return {"unparsed_lines": 0, "imports": [
                {"symbol": batch.BLOCKER, "provider": "CoreGraphics", "weak": path.name != "B"}]}
        mock = Mock(side_effect=inspect)
        result = batch.collect(Path("/bundle"), images, mock, provider_aliases)
        self.assertEqual(mock.call_count, 3)
        self.assertEqual(result["status"], "partial")
        self.assertEqual(result["findings"][0]["consumers"], ["A", "AliasA", "B"])
        self.assertFalse(result["findings"][0]["weak"])
        self.assertEqual(result["unmapped"][0]["status"], "provider_ambiguous")

    def test_provider_cache_and_reexport_evidence(self):
        dep, child = batch.COREGRAPHICS, "/usr/lib/libchild.dylib"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in [dep, child]:
                path = root / name.lstrip("/")
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            inspect = Mock(side_effect=lambda path: ({"_direct"} if path.name == "CoreGraphics"
                                                       else {"_child"}, set(), set()))
            links = Mock(side_effect=lambda path: [child] if path.name == "CoreGraphics" else [dep])
            rows = {dep: {"status": "runtime_file_present"}}
            source = {"status": "collected", "findings": [
                {"dependency": dep, "symbol": sym, "consumers": ["A"], "weak": False}
                for sym in ["_direct", "_child", "_missing", "_missing2"]]}
            result = batch.compare(source, rows, root, inspect, links)
            self.assertEqual([r["status"] for r in result["findings"]],
                             ["direct_export_observed", "reexport_chain_definition_observed",
                              "not_observed_in_provider", "not_observed_in_provider"])
            self.assertEqual(inspect.call_count, 2)
            self.assertEqual(links.call_count, 2)
            self.assertFalse(result["runtime_verified"])
            links.side_effect = ValueError("bad link data")
            result = batch.compare(source, rows, root, inspect, links)
            self.assertEqual(result["findings"][-1]["status"], "reexport_coverage_incomplete")

    def test_lookup_known_blocker_first_and_no_unverified_abi_calls(self):
        row = {"dependency": batch.COREGRAPHICS, "symbol": batch.BLOCKER,
               "status": "not_observed_in_provider", "consumers": ["SceneKit"], "weak": False}
        comparison = {"batch_symbols": {"status": "collected", "findings": [
            row, dict(row, symbol="_@unsafe"), dict(row, symbol="_already", status="direct_export_observed")]}}
        def execute(_binary, args, timeout):
            self.assertEqual(args, [batch.COREGRAPHICS, batch.BLOCKER[1:]])
            self.assertEqual(timeout, 8)
            return {"exit_code": 0, "timed_out": False, "stdout": "PROVIDER_OPEN_OK\nUNRESOLVED\n"}
        result = batch.lookup(comparison, "probe", execute, classify, budget=1)
        self.assertEqual(result["counts"], {"not_tested": 1, "unresolved": 1, "not_tested_budget": 7})
        self.assertFalse(result["abi_verified"])
        self.assertFalse(result["runtime_verified"])

    def test_provider_failure_skips_remaining_batches(self):
        dep = batch.COREGRAPHICS
        r = {"dependency": dep, "status": "not_observed_in_provider", "consumers": ["A"], "weak": False}
        findings = [dict(r, symbol="_test" + str(i)) for i in range(100)]
        def execute(_binary, args, timeout):
            return {"exit_code": 20, "timed_out": False, "stdout": "PROVIDER_OPEN_FAILED\n"}
        result = batch.lookup({"batch_symbols": {"findings": findings}}, "probe", execute, classify, budget=5)
        self.assertEqual(result["by_provider"][dep]["provider_open_failed"], 64)
        self.assertEqual(result["by_provider"][dep]["not_tested_provider_open_failed"], 37)
        self.assertNotIn("unresolved", result["by_provider"][dep])

    def test_failed_inventory_retains_errors(self):
        image = {"path": "A", "analysis_status": "x86_64", "load_commands": []}
        result = batch.collect(Path("/bundle"), [image], Mock(side_effect=OSError("no nm")), provider_aliases)
        self.assertEqual(result["status"], "partial")
        self.assertEqual(result["inspected_images"], 0)
        self.assertEqual(result["errors"][0]["path"], "A")


if __name__ == "__main__":
    unittest.main()
