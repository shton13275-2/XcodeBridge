import unittest
from scripts.xb17_batch_symbols import startup_triage


class StartupScopeTests(unittest.TestCase):
    def test_trace_scope_and_unknown_reasons(self):
        base = dict(dependency="/usr/lib/libSystem.B.dylib", weak=False,
                    status="provider_unverified", runtime_status="not_tested_budget")
        rows = [dict(base, symbol="_a", consumers=["entry", "plugin"]),
                dict(base, symbol="_b", consumers=["plugin"], runtime_status="unresolved"),
                dict(base, symbol="_c", consumers=[])]
        result = startup_triage(rows, {"entry_trace": {"visited": ["entry"], "unresolved": [["entry", "missing"]]}})
        by_symbol = {r["symbol"]: r for r in result["findings"]}
        self.assertEqual(by_symbol["_a"]["trace_consumers"], ["entry"])
        self.assertEqual(by_symbol["_b"]["startup_scope"], "outside_observed_trace")
        self.assertEqual(by_symbol["_b"]["priority"], "candidate_strong")
        self.assertEqual(by_symbol["_c"]["startup_scope"], "unknown")
        self.assertEqual(result["unknown_reasons"], {"not_tested_budget": 2})
        self.assertEqual(result["trace_unresolved_count"], 1)
        self.assertFalse(result["complete_startup_closure"])
        self.assertEqual(startup_triage(rows)["findings"][0]["startup_scope"], "unknown")
