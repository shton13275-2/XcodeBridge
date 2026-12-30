import struct
import tempfile
import unittest
from pathlib import Path

from xcodebridge.chained_file_analysis import analyze_chained_fixup_file
from xcodebridge.dependencies import analyze_files


def dylib_image(install_name=None, dependencies=(), rpaths=(), cpu_type=0x01000007, cpu_subtype=3, file_type=6):
    commands = []
    for command_id, value in [(0xD, install_name)] + [(0xC, item) for item in dependencies]:
        if value is None:
            continue
        encoded = value.encode("utf-8") + b"\0"
        command_size = (24 + len(encoded) + 3) & ~3
        padding = b"\0" * (command_size - 24 - len(encoded))
        commands.append(
            struct.pack("<IIIIII", command_id, command_size, 24, 0, 0, 0)
            + encoded
            + padding
        )
    for value in rpaths:
        encoded = value.encode("utf-8") + b"\0"
        command_size = (12 + len(encoded) + 3) & ~3
        commands.append(
            struct.pack("<III", 0x8000001C, command_size, 12)
            + encoded
            + b"\0" * (command_size - 12 - len(encoded))
        )
    command_bytes = b"".join(commands)
    header = struct.pack(
        "<IiiIIIII", 0xFEEDFACF, cpu_type, cpu_subtype, file_type, len(commands),
        len(command_bytes), 0, 0
    )
    return header + command_bytes


def fat_binary(images):
    """Build a minimal big-endian FAT32 container from thin Mach-O fixtures."""
    table_end = 8 + 20 * len(images)
    records = []
    payload = []
    offset = table_end
    for image in images:
        cpu_type, cpu_subtype = struct.unpack_from("<ii", image, 4)
        records.append(struct.pack(">iiIII", cpu_type, cpu_subtype, offset, len(image), 0))
        payload.append(image)
        offset += len(image)
    return struct.pack(">II", 0xCAFEBABE, len(images)) + b"".join(records) + b"".join(payload)


class StaticDependencyAnalysisTests(unittest.TestCase):
    def test_macos_x86_64_executable_lib64_flag_matches_plain_dylib(self):
        name = "@rpath/XB16Kit.framework/XB16Kit"
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "XB16Editor"
            kit = Path(directory) / "XB16Kit"
            app.write_bytes(dylib_image(dependencies=[name], cpu_subtype=3 - (1 << 31), file_type=2))
            kit.write_bytes(dylib_image(install_name=name))
            report = analyze_files([app, kit])
            self.assertEqual(report["images"][0]["cpu_subtype"], 3 - (1 << 31))
            self.assertEqual(report["dependencies"][0]["resolution"], "resolved_exact")
            for changes in ({"cpu_type": 0x0100000c}, {"cpu_subtype": 8},
                            {"cpu_subtype": 0x40000003}, {"file_type": 2}):
                with self.subTest(changes=changes):
                    kit.write_bytes(dylib_image(install_name=name, **changes))
                    edge = analyze_files([app, kit])["dependencies"][0]
                    self.assertEqual(edge["resolution"], "architecture_mismatch")
                    self.assertIsNone(edge["target"])

    def test_lib64_selects_only_the_compatible_chained_dependency_slice(self):
        name = "@rpath/XB16Kit.framework/XB16Kit"
        with tempfile.TemporaryDirectory() as directory:
            app, kit = Path(directory) / "XB16Editor", Path(directory) / "XB16Kit"
            app.write_bytes(dylib_image(dependencies=[name], cpu_subtype=3 - (1 << 31), file_type=2))
            kit.write_bytes(fat_binary([dylib_image(install_name=name, cpu_subtype=8),
                                        dylib_image(install_name=name, cpu_subtype=3)]))
            report = analyze_chained_fixup_file(app, dependency_paths={name: kit})
            selection = report["slices"][0]["dependency_selection"][0]
            self.assertEqual(selection["status"], "dependency_image_selected")
            self.assertEqual(selection["selected_slice_index"], 1)

    def test_lib64_exception_does_not_mask_arm64_or_dylib_only_flags(self):
        with tempfile.TemporaryDirectory() as directory:
            app, kit = Path(directory) / "app", Path(directory) / "kit"
            for cpu, kind in ((0x0100000c, 2), (0x01000007, 6)):
                app.write_bytes(dylib_image(dependencies=["@loader_path/kit"], cpu_type=cpu,
                                            cpu_subtype=3 - (1 << 31), file_type=kind))
                kit.write_bytes(dylib_image(cpu_type=cpu))
                edge = analyze_files([app, kit])["dependencies"][0]
                self.assertEqual(edge["resolution"], "architecture_mismatch")

    def test_exact_install_name_match_creates_resolved_edge(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            app = root / "App"
            library = root / "libB.dylib"
            app.write_bytes(dylib_image(dependencies=["@rpath/libB.dylib"]))
            library.write_bytes(dylib_image(install_name="@rpath/libB.dylib"))

            report = analyze_files([app, library])

        self.assertEqual(report["analysis_mode"], "static_metadata_only")
        self.assertEqual(len(report["images"]), 2)
        self.assertEqual(report["dependencies"][0]["resolution"], "resolved_exact")
        self.assertEqual(report["dependencies"][0]["target"], report["images"][1]["id"])

    def test_loader_path_dependency_resolves_against_supplied_image_path(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / "Bundle"
            app = root / "Contents" / "MacOS" / "App"
            library = root / "Contents" / "Frameworks" / "libA.dylib"
            app.parent.mkdir(parents=True)
            library.parent.mkdir(parents=True)
            app.write_bytes(dylib_image(dependencies=["@loader_path/../Frameworks/libA.dylib"]))
            library.write_bytes(dylib_image(install_name="/private/lib/libA.dylib"))
            report = analyze_files([app, library])
        edge = report["dependencies"][0]
        self.assertEqual(edge["resolution"], "resolved_loader_path")
        self.assertEqual(edge["target"], report["images"][1]["id"])

    def test_rpath_loader_relative_expansion_resolves_in_declared_order(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / "Bundle"
            app = root / "Contents" / "MacOS" / "App"
            library = root / "Contents" / "Frameworks" / "libB.dylib"
            app.parent.mkdir(parents=True)
            library.parent.mkdir(parents=True)
            app.write_bytes(dylib_image(dependencies=["@rpath/libB.dylib"], rpaths=["@loader_path/../Frameworks"]))
            library.write_bytes(dylib_image(install_name="/private/lib/libB.dylib"))
            report = analyze_files([app, library])
        edge = report["dependencies"][0]
        self.assertEqual(edge["resolution"], "resolved_rpath")
        self.assertEqual(edge["target"], report["images"][1]["id"])

    def test_executable_path_is_never_guessed(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "App"
            app.write_bytes(dylib_image(dependencies=["@executable_path/../Frameworks/libC.dylib"]))
            report = analyze_files([app])
        self.assertEqual(report["dependencies"][0]["resolution"], "requires_dyld_context")
    def test_system_dependency_is_classified_without_file_access(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / "App"
            binary.write_bytes(dylib_image(dependencies=["/usr/lib/libSystem.B.dylib"]))
            report = analyze_files([binary])

        edge = report["dependencies"][0]
        self.assertEqual(edge["resolution"], "system_dependency")
        self.assertIsNone(edge["target"])

    def test_rpath_basename_match_is_only_a_candidate(self):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "App"
            library = Path(directory) / "libB.dylib"
            app.write_bytes(dylib_image(dependencies=["@rpath/libB.dylib"]))
            library.write_bytes(dylib_image(install_name="/private/lib/libB.dylib"))
            report = analyze_files([app, library])

        self.assertEqual(report["dependencies"][0]["resolution"], "candidate_only")
        self.assertIsNone(report["dependencies"][0]["target"])


    def test_exact_name_with_only_wrong_architecture_is_reported(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            app = root / "App"
            arm_library = root / "libShared.dylib"
            app.write_bytes(dylib_image(
                dependencies=["/Frameworks/libShared.dylib"],
                cpu_type=0x01000007,
                cpu_subtype=3,
            ))
            arm_library.write_bytes(dylib_image(
                install_name="/Frameworks/libShared.dylib",
                cpu_type=0x0100000C,
                cpu_subtype=0,
            ))
            report = analyze_files([app, arm_library])

        edge = report["dependencies"][0]
        self.assertEqual(edge["resolution"], "architecture_mismatch")
        self.assertIsNone(edge["target"])

    def test_duplicate_exact_install_names_are_ambiguous(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            app = root / "App"
            first = root / "First.dylib"
            second = root / "Second.dylib"
            app.write_bytes(dylib_image(dependencies=["/Frameworks/libShared.dylib"]))
            first.write_bytes(dylib_image(install_name="/Frameworks/libShared.dylib"))
            second.write_bytes(dylib_image(install_name="/Frameworks/libShared.dylib"))
            report = analyze_files([app, first, second])

        edge = report["dependencies"][0]
        self.assertEqual(edge["resolution"], "ambiguous")
        self.assertIsNone(edge["target"])

    def test_fat_images_resolve_dependencies_per_architecture_slice(self):
        x86 = (0x01000007, 3)
        arm = (0x0100000C, 0)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            app = root / "UniversalApp"
            library = root / "UniversalLibrary"
            app.write_bytes(fat_binary([
                dylib_image(dependencies=["@rpath/libShared.dylib"], cpu_type=x86[0], cpu_subtype=x86[1]),
                dylib_image(dependencies=["@rpath/libShared.dylib"], cpu_type=arm[0], cpu_subtype=arm[1]),
            ]))
            library.write_bytes(fat_binary([
                dylib_image(install_name="@rpath/libShared.dylib", cpu_type=x86[0], cpu_subtype=x86[1]),
                dylib_image(install_name="@rpath/libShared.dylib", cpu_type=arm[0], cpu_subtype=arm[1]),
            ]))
            report = analyze_files([app, library])

        self.assertEqual(len(report["images"]), 4)
        self.assertEqual([edge["resolution"] for edge in report["dependencies"]], ["resolved_exact", "resolved_exact"])
        self.assertEqual(len({edge["target"] for edge in report["dependencies"]}), 2)

    def test_resolved_dependency_cycle_is_reported(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            first = root / "First.dylib"
            second = root / "Second.dylib"
            first.write_bytes(dylib_image(
                install_name="/Frameworks/First.dylib",
                dependencies=["/Frameworks/Second.dylib"],
            ))
            second.write_bytes(dylib_image(
                install_name="/Frameworks/Second.dylib",
                dependencies=["/Frameworks/First.dylib"],
            ))
            report = analyze_files([first, second])

        self.assertEqual(len(report["dependency_cycles"]), 1)
        self.assertEqual(
            report["dependency_cycles"][0]["images"],
            sorted(image["id"] for image in report["images"]),
        )

    def test_parse_errors_are_reported_per_file(self):
        with tempfile.TemporaryDirectory() as directory:
            bad = Path(directory) / "bad.bin"
            bad.write_bytes(b"not a Mach-O")
            report = analyze_files([bad])

        self.assertEqual(report["files"][0]["status"], "error")
        self.assertEqual(report["images"], [])
        self.assertEqual(report["dependencies"], [])

    def test_empty_input_is_rejected(self):
        with self.assertRaises(ValueError):
            analyze_files([])


if __name__ == "__main__":
    unittest.main()
