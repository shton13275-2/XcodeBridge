import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

from xcodebridge.macho import parse_file

sys.path.insert(0, str(Path(__file__).parent / "xb9"))
from generate_macho_chained_file_fixture import (
    CHAINED_FIXUPS_FILE_OFFSET,
    POINTER_FORMAT,
    POINTER_TARGET_OFFSET,
    SEGMENT_FILE_OFFSET,
    PAGE_START,
    DATA_SEGMENT_INDEX,
    build_fixture,
    write_fixtures,
)


class ChainedFileFixtureTests(unittest.TestCase):
    def test_generated_file_is_parsed_and_contains_one_rebase_word(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "fixture.macho"
            path.write_bytes(build_fixture())
            parsed = parse_file(path)

        image = parsed.slices[0].image
        command = next(
            item for item in image.commands
            if item.name == "LC_DYLD_CHAINED_FIXUPS"
        )
        chained = command.details["chained_fixups"]
        segment = chained["segments"][DATA_SEGMENT_INDEX]
        word = segment["page_start_chains_decoded"][0]["words"][0]

        self.assertEqual(image.cpu_type, 0x0100000C)
        self.assertEqual(segment["segment_index"], DATA_SEGMENT_INDEX)
        self.assertEqual(segment["pointer_format"], POINTER_FORMAT)
        self.assertEqual(word["file_offset"], SEGMENT_FILE_OFFSET + PAGE_START)
        self.assertEqual(word["decoded"]["kind"], "rebase")
        self.assertEqual(word["decoded"]["target"], POINTER_TARGET_OFFSET)
        self.assertEqual(command.details["data_offset"], CHAINED_FIXUPS_FILE_OFFSET)

    def test_writer_manifest_and_hash(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary)
            manifest = write_fixtures(output)
            record = manifest["cases"]["valid"]
            data = (output / record["file"]).read_bytes()
    
        self.assertEqual(record["size_bytes"], len(data))
        self.assertEqual(record["sha256"], hashlib.sha256(data).hexdigest())
        self.assertFalse(manifest["apple_sdk_used"])
        self.assertTrue((output / "fixture-manifest.json").is_file())


if __name__ == "__main__":
    unittest.main()
