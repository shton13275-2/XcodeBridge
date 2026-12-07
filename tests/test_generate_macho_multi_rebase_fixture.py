import hashlib, struct, sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/"xb9"))
from generate_macho_multi_rebase_fixture import build, write, FILE_SIZE, DATA_OFF, LINKEDIT_OFF

class MultiRebaseFixtureTests(unittest.TestCase):
    def test_header_and_load_commands(self):
        data=build()
        self.assertEqual(len(data),FILE_SIZE)
        h=struct.unpack_from("<IiiIIIII",data)
        self.assertEqual(h[:5],(0xFEEDFACF,0x01000007,3,2,5))
        self.assertEqual(h[5],288)
        self.assertEqual(data[LINKEDIT_OFF:LINKEDIT_OFF+9],
                         bytes((0x11,0x21,0,0x52,0x21,0x18,0x60,1,0)))
    def test_three_original_pointers(self):
        data=build()
        self.assertEqual(struct.unpack_from("<QQ",data,DATA_OFF),(0x100001000,0x100001000))
        self.assertEqual(struct.unpack_from("<Q",data,DATA_OFF+0x18)[0],0x100001010)
    def test_bad_offset_fixture(self):
        self.assertIn(bytes((0x21,0x80,0x20,0x52)),build(bad_offset=True))
    def test_truncated_uleb_fixture(self):
        self.assertEqual(build(truncated=True)[LINKEDIT_OFF:LINKEDIT_OFF+8],
                         bytes((0x11,0x21,0,0x52,0x21,0x18,0x60,0x80)))
    def test_bad_target_fixture(self):
        self.assertEqual(struct.unpack_from("<Q",build(bad_target=True),DATA_OFF)[0],
                         0x100003000)
    def test_writer_hashes(self):
        with tempfile.TemporaryDirectory() as d:
            m=write(Path(d))
            self.assertEqual(set(m["cases"]),{
                "valid","bad-offset","truncated-uleb","bad-target",
                "bad-protection","oversized-span"})
            for c in m["cases"].values():
                raw=(Path(d)/c["file"]).read_bytes()
                self.assertEqual(hashlib.sha256(raw).hexdigest(),c["sha256"])
if __name__=="__main__": unittest.main()
