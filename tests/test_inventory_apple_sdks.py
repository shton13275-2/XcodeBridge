import tempfile
import unittest
from pathlib import Path

from scripts import inventory_apple_sdks as inventory


class AppleSdkInventoryTests(unittest.TestCase):
    def test_missing_sdk_roots_are_reported_without_guessing(self):
        report = inventory.inventory_apple_sdks(env={}, system="Unknown")
        self.assertEqual(report["status"], "no_macos_sdk_candidate_found")
        self.assertEqual(report["search_roots"], [])
        self.assertEqual(report["sdk_candidates"], [])
        self.assertTrue(report["read_only"])

    def test_detects_structural_sdk_markers_and_framework_headers(self):
        with tempfile.TemporaryDirectory() as temporary:
            sdk = Path(temporary) / "MacOSX.fake.sdk"
            for relative in (
                "SDKSettings.plist",
                "usr/include",
                "usr/lib",
                "System/Library/Frameworks",
                "System/Library/Frameworks/Foundation.framework/Headers",
                "System/Library/Frameworks/AppKit.framework/Headers",
            ):
                target = sdk / relative
                target.mkdir(parents=True, exist_ok=True)
            report = inventory.inventory_apple_sdks(
                env={"SDKROOT": str(sdk)},
                system="Windows",
            )
        self.assertEqual(report["status"], "macos_sdk_candidate_found")
        self.assertEqual(report["apple_macos_sdk_candidate_count"], 1)
        candidate = report["sdk_candidates"][0]
        self.assertTrue(candidate["looks_like_macos_sdk"])
        self.assertEqual(candidate["frameworks_found"], ["Foundation", "AppKit"])
        self.assertTrue(candidate["framework_headers_present"]["Foundation"])

    def test_sdk_directory_parent_is_enumerated_non_recursively(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / "SDKs"
            sdk = root / "MacOSX.test.sdk"
            sdk.mkdir(parents=True)
            report = inventory.inventory_apple_sdks(
                env={"SDKROOT": str(root)},
                system="Linux",
            )
        self.assertEqual(len(report["sdk_candidates"]), 1)
        self.assertEqual(report["sdk_candidates"][0]["path"], str(sdk))
        self.assertFalse(report["sdk_candidates"][0]["looks_like_macos_sdk"])

    def test_developer_dir_checks_only_documented_sdk_roots(self):
        with tempfile.TemporaryDirectory() as temporary:
            developer = Path(temporary) / "Developer"
            sdk = developer / "Platforms" / "MacOSX.platform" / "Developer" / "SDKs" / "MacOSX.sdk"
            sdk.mkdir(parents=True)
            report = inventory.inventory_apple_sdks(
                env={"DEVELOPER_DIR": str(developer)},
                system="Windows",
            )
        self.assertEqual(len(report["sdk_candidates"]), 1)
        self.assertEqual(report["sdk_candidates"][0]["path"], str(sdk))

    def test_framework_directories_without_sdk_markers_are_not_a_sdk(self):
        with tempfile.TemporaryDirectory() as temporary:
            sdk = Path(temporary) / "MacOSX.incomplete.sdk"
            (sdk / "System/Library/Frameworks/Foundation.framework").mkdir(parents=True)
            report = inventory.inventory_apple_sdks(
                env={"SDKROOT": str(sdk)},
                system="Linux",
            )
        self.assertEqual(report["status"], "no_macos_sdk_candidate_found")
        self.assertEqual(report["sdk_candidates"][0]["frameworks_found"], ["Foundation"])
        self.assertFalse(report["sdk_candidates"][0]["looks_like_macos_sdk"])

    def test_candidate_enumeration_is_bounded(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for index in range(inventory.MAX_SDK_CHILDREN + 5):
                (root / f"MacOSX{index}.sdk").mkdir()
            candidates, _ = inventory._sdk_candidates([root])
        self.assertEqual(len(candidates), inventory.MAX_SDK_CHILDREN)


if __name__ == "__main__":
    unittest.main()
