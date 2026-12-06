import hashlib, struct, sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent/"xb9"))
from generate_macho_rebase_fixture import (
    DATA_FILE_OFFSET,DATA_SIZE,ENTRY_OFFSET,FILE_SIZE,LINKEDIT_FILE_OFFSET,
    PREFERRED_POINTER,build_fixture,encode_uleb128,write_fixtures)

class MachORebaseFixtureTests(unittest.TestCase):
    def test_header_segments_and_dyld_info(self):
        data=build_fixture()
        self.assertEqual(len(data),FILE_SIZE)
        fields=struct.unpack_from("<IiiIIIII",data,0)
        self.assertEqual(fields[:5],(0xFEEDFACF,0x01000007,3,2,5))
        self.assertEqual(fields[5],288)
        cursor=32
        names=[]
        for _ in range(3):
            cmd,size=struct.unpack_from("<II",data,cursor)
            self.assertEqual((cmd,size),(0x19,72))
            seg=struct.unpack_from("<II16sQQQQiiII",data,cursor)
            names.append(seg[2].rstrip(b"\0"))
            cursor+=size
        self.assertEqual(names,[b"__TEXT",b"__DATA",b"__LINKEDIT"])
        dyld=struct.unpack_from("<IIIIIIIIIIII",data,cursor)
        self.assertEqual(dyld[:4],(0x80000022,48,LINKEDIT_FILE_OFFSET,5))
        self.assertEqual(dyld[4:],(0,0,0,0,0,0,0,0))
        cursor+=dyld[1]
        self.assertEqual(struct.unpack_from("<IIQQ",data,cursor),
                         (0x80000028,24,ENTRY_OFFSET,0))
    def test_preferred_pointer_and_opcode_stream(self):
        data=build_fixture()
        self.assertEqual(struct.unpack_from("<Q",data,DATA_FILE_OFFSET)[0],PREFERRED_POINTER)
        self.assertEqual(data[LINKEDIT_FILE_OFFSET:LINKEDIT_FILE_OFFSET+5],
                         bytes((0x11,0x21,0,0x51,0)))
        self.assertEqual(data[ENTRY_OFFSET:ENTRY_OFFSET+6],bytes.fromhex("B82A000000C3"))
    def test_out_of_range_rebase_offset(self):
        data=build_fixture(rebase_offset=DATA_SIZE)
        self.assertEqual(data[LINKEDIT_FILE_OFFSET:LINKEDIT_FILE_OFFSET+6],
                         bytes((0x11,0x21,0x80,0x20,0x51,0)))
    def test_truncated_uleb(self):
        data=build_fixture(truncated_uleb=True)
        self.assertEqual(data[LINKEDIT_FILE_OFFSET:LINKEDIT_FILE_OFFSET+3],
                         bytes((0x11,0x21,0x80)))
    def test_uleb128_boundaries(self):
        self.assertEqual(encode_uleb128(0),b"\x00")
        self.assertEqual(encode_uleb128(127),b"\x7f")
        self.assertEqual(encode_uleb128(128),b"\x80\x01")
        self.assertEqual(encode_uleb128(4096),b"\x80\x20")
    def test_writer_manifest_and_hashes(self):
        with tempfile.TemporaryDirectory() as temporary:
            out=Path(temporary)
            manifest=write_fixtures(out)
            self.assertEqual(set(manifest["cases"]),
                {"valid","rebase-out-of-range","rebase-truncated-uleb"})
            for record in manifest["cases"].values():
                data=(out/record["file"]).read_bytes()
                self.assertEqual(len(data),FILE_SIZE)
                self.assertEqual(hashlib.sha256(data).hexdigest(),record["sha256"])
            self.assertTrue((out/"fixture-manifest.json").is_file())
if __name__=="__main__":
    unittest.main()
