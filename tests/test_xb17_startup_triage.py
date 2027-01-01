import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from xb17_batch_symbols import startup_triage, COREGRAPHICS, BLOCKER, ACCELERATE


class StartupTriageTests(unittest.TestCase):
    def test_evidence_not_assumptions(self):
        def row(dep, sym, status, weak=False):
            return dict(dependency=dep, symbol=sym, runtime_status=status,
                        weak=weak, consumers=["SceneKit"])
        result = startup_triage([
            row(COREGRAPHICS, BLOCKER, "unresolved"),
            row(COREGRAPHICS, "_other", "unresolved"),
            row(ACCELERATE, "_vImageDecodeVectorHalf", "unresolved", True),
            row(ACCELERATE, "_unknown", "provider_open_failed"),
            row(ACCELERATE, "_present", "resolved"),
        ])
        self.assertEqual(result["counts"], {
            "P0_historical_blocker": 1, "candidate_strong": 1,
            "candidate_weak": 1, "unknown": 1, "lookup_resolved": 1})
        self.assertEqual(result["by_genre"]["image_processing"]["candidate_weak"], 1)
        self.assertFalse(result["complete_startup_closure"])
        self.assertFalse(result["current_launch_verified"])
        self.assertEqual(startup_triage([row(COREGRAPHICS, BLOCKER, "resolved")])
                         ["counts"], {"lookup_resolved": 1})


if __name__ == "__main__":
    unittest.main()
