import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from scripts import inspect_darling_toolchain_packages as inventory


class DarlingPackageInventoryTests(unittest.TestCase):
    def test_matches_compiler_linker_and_sdk_payloads(self):
        with tempfile.TemporaryDirectory() as temporary:
            archive_dir = Path(temporary)
            package_dir = archive_dir / "nested"
            package_dir.mkdir()
            package = package_dir / "darling-cli_1.0_amd64.deb"
            package.touch()
            calls = []

            def fake_runner(args, **kwargs):
                calls.append(args)
                if args[1] == "-f":
                    return type("Result", (), {
                        "stdout": "Package: darling-cli\nVersion: 1.0\nDepends: darling-core\n"
                    })()
                return type("Result", (), {
                    "stdout": (
                        "drwxr-xr-x root/root 0 2026-01-01 ./usr/bin/\n"
                        "-rwxr-xr-x root/root 123 2026-01-01 ./usr/bin/clang\n"
                        "-rwxr-xr-x root/root 123 2026-01-01 ./usr/bin/clang++\n"
                        "-rwxr-xr-x root/root 123 2026-01-01 ./usr/bin/ld64\n"
                        "-rwxr-xr-x root/root 123 2026-01-01 ./usr/bin/llvm-ar\n"
                        "-rwxr-xr-x root/root 123 2026-01-01 ./usr/bin/swiftc\n"
                        "drwxr-xr-x root/root 0 2026-01-01 ./SDKs/MacOSX.sdk/\n"
                        "-rw-r--r-- root/root 10 2026-01-01 ./usr/include/stdio.h\n"
                        "-rw-r--r-- root/root 10 2026-01-01 ./usr/share/doc/readme.txt\n"
                    )
                })()

            result = inventory.inspect_archive(archive_dir, runner=fake_runner)
            self.assertEqual(result["archive_package_count"], 1)
            package_result = result["packages"][0]
            self.assertEqual(package_result["name"], "darling-cli")
            self.assertEqual(package_result["version"], "1.0")
            self.assertIn("./usr/bin/clang", package_result["candidate_entries"])
            self.assertIn("./usr/bin/clang++", package_result["candidate_entries"])
            self.assertIn("./usr/bin/ld64", package_result["candidate_entries"])
            self.assertIn("./usr/bin/llvm-ar", package_result["candidate_entries"])
            self.assertIn("./usr/bin/swiftc", package_result["candidate_entries"])
            self.assertIn("./SDKs/MacOSX.sdk/", package_result["candidate_entries"])
            self.assertIn("./usr/include/stdio.h", package_result["candidate_entries"])
            self.assertNotIn("./usr/share/doc/readme.txt", package_result["candidate_entries"])
            self.assertEqual(len(calls), 2)

    def test_empty_archive_is_reported_without_installing_anything(self):
        with tempfile.TemporaryDirectory() as temporary:
            result = inventory.inspect_archive(Path(temporary))
        self.assertEqual(result["archive_package_count"], 0)
        self.assertEqual(result["packages"], [])


if __name__ == "__main__":
    unittest.main()
