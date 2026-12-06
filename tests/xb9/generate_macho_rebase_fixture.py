#!/usr/bin/env python3
"""Generate bounded synthetic Mach-O fixtures for the XB9-15 rebase probe."""
from __future__ import annotations
import argparse, hashlib, json, struct
from pathlib import Path

MH_MAGIC_64=0xFEEDFACF
MH_EXECUTE=2
CPU_TYPE_X86_64=0x01000007
CPU_SUBTYPE_X86_64_ALL=3
LC_SEGMENT_64=0x19
LC_DYLD_INFO_ONLY=0x80000022
LC_MAIN=0x80000028
VM_PROT_READ=1
VM_PROT_WRITE=2
VM_PROT_EXECUTE=4
FILE_SIZE=0x4000
TEXT_SIZE=0x2000
DATA_FILE_OFFSET=0x2000
DATA_SIZE=0x1000
LINKEDIT_FILE_OFFSET=0x3000
LINKEDIT_SIZE=0x1000
ENTRY_OFFSET=0x1000
PREFERRED_BASE=0x100000000
PREFERRED_POINTER=PREFERRED_BASE+ENTRY_OFFSET
ENTRY_CODE=bytes.fromhex("B82A000000C3")
HEADER=struct.Struct("<IiiIIIII")
SEGMENT=struct.Struct("<II16sQQQQiiII")
DYLD_INFO=struct.Struct("<IIIIIIIIIIII")
ENTRY=struct.Struct("<IIQQ")

def encode_uleb128(value: int) -> bytes:
    if value<0: raise ValueError("ULEB128 cannot encode a negative value")
    out=bytearray()
    while True:
        byte=value&0x7F
        value >>= 7
        out.append(byte|(0x80 if value else 0))
        if not value: return bytes(out)

def build_fixture(rebase_offset: int=0, truncated_uleb: bool=False) -> bytes:
    if truncated_uleb:
        rebase=bytes((0x11,0x21,0x80))
    else:
        rebase=bytes((0x11,0x21))+encode_uleb128(rebase_offset)+bytes((0x51,0))
    def segment(name,vmaddr,size,fileoff,maxprot,initprot):
        return SEGMENT.pack(LC_SEGMENT_64,SEGMENT.size,name.ljust(16,b"\0"),
                            vmaddr,size,fileoff,size,maxprot,initprot,0,0)
    commands_size=3*SEGMENT.size+DYLD_INFO.size+ENTRY.size
    header=HEADER.pack(MH_MAGIC_64,CPU_TYPE_X86_64,CPU_SUBTYPE_X86_64_ALL,
                       MH_EXECUTE,5,commands_size,0,0)
    text=segment(b"__TEXT",PREFERRED_BASE,TEXT_SIZE,0,5,5)
    data=segment(b"__DATA",PREFERRED_BASE+DATA_FILE_OFFSET,DATA_SIZE,
                 DATA_FILE_OFFSET,3,3)
    linkedit=segment(b"__LINKEDIT",PREFERRED_BASE+LINKEDIT_FILE_OFFSET,
                     LINKEDIT_SIZE,LINKEDIT_FILE_OFFSET,1,1)
    dyld=DYLD_INFO.pack(LC_DYLD_INFO_ONLY,DYLD_INFO.size,
                        LINKEDIT_FILE_OFFSET,len(rebase),0,0,0,0,0,0,0,0)
    entry=ENTRY.pack(LC_MAIN,ENTRY.size,ENTRY_OFFSET,0)
    image=bytearray(FILE_SIZE)
    commands=header+text+data+linkedit+dyld+entry
    image[:len(commands)]=commands
    image[ENTRY_OFFSET:ENTRY_OFFSET+len(ENTRY_CODE)]=ENTRY_CODE
    struct.pack_into("<Q",image,DATA_FILE_OFFSET,PREFERRED_POINTER)
    image[LINKEDIT_FILE_OFFSET:LINKEDIT_FILE_OFFSET+len(rebase)]=rebase
    return bytes(image)

def write_fixtures(output_dir: Path) -> dict:
    output_dir.mkdir(parents=True,exist_ok=True)
    cases={"valid":build_fixture(),
           "rebase-out-of-range":build_fixture(rebase_offset=DATA_SIZE),
           "rebase-truncated-uleb":build_fixture(truncated_uleb=True)}
    manifest={"schema_version":1,
      "fixture_kind":"synthetic_macho_single_in_image_pointer_rebase",
      "file_size":FILE_SIZE,"preferred_base":PREFERRED_BASE,
      "pointer_file_offset":DATA_FILE_OFFSET,"preferred_pointer":PREFERRED_POINTER,
      "entry_offset":ENTRY_OFFSET,"entry_machine_code_hex":ENTRY_CODE.hex(),
      "rebase_opcode_bytes_hex":cases["valid"][LINKEDIT_FILE_OFFSET:LINKEDIT_FILE_OFFSET+5].hex(),
      "apple_sdk_used":False,"cases":{},
      "limitations":["Exactly three contiguous segments: __TEXT, __DATA, __LINKEDIT.",
       "Exactly one REBASE_TYPE_POINTER fixup in __DATA using classic dyld rebase opcodes.",
       "No binds, dylibs, chained fixups, symbols, Objective-C/Swift metadata, or frameworks.",
       "The entry is mov eax, 42; ret and does not implement Darwin startup ABI.",
       "This is a test-only subset, not a general Mach-O loader or dyld."]}
    for name,data in cases.items():
        filename=f"{name}.macho"
        (output_dir/filename).write_bytes(data)
        manifest["cases"][name]={"file":filename,"size_bytes":len(data),
                                 "sha256":hashlib.sha256(data).hexdigest()}
    (output_dir/"fixture-manifest.json").write_text(
        json.dumps(manifest,indent=2,sort_keys=True)+"\n",encoding="utf-8")
    return manifest

def main() -> int:
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir",type=Path,required=True)
    args=parser.parse_args()
    print(json.dumps(write_fixtures(args.output_dir),indent=2,sort_keys=True))
    return 0
if __name__=="__main__":
    raise SystemExit(main())
