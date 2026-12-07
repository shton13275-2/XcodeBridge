#!/usr/bin/env python3
"""Generate bounded synthetic Mach-O fixtures for XB9-16."""
from __future__ import annotations
import argparse, hashlib, json, struct
from pathlib import Path

FILE_SIZE=0x4000
DATA_OFF=0x2000
LINKEDIT_OFF=0x3000
DATA_SIZE=0x1000
TEXT_SIZE=0x2000
BASE=0x100000000
ENTRY=0x1000
ENTRY2=0x1010
HEADER=struct.Struct("<IiiIIIII")
SEG=struct.Struct("<II16sQQQQiiII")
DYLD=struct.Struct("<IIIIIIIIIIII")
MAIN=struct.Struct("<IIQQ")

def uleb(value: int) -> bytes:
    if value < 0: raise ValueError("negative ULEB128")
    out=bytearray()
    while True:
        b=value & 0x7f
        value >>= 7
        out.append(b | (0x80 if value else 0))
        if not value: return bytes(out)

def build(*, bad_offset=False, truncated=False, bad_target=False,
          writable_executable=False, oversized_span=False) -> bytes:
    stream=(bytes((0x11,0x21))+uleb(DATA_SIZE if bad_offset else 0)+
            bytes((0x52,0x21,0x18,0x60,0x01,0x00)))
    if truncated: stream=bytes((0x11,0x21,0x00,0x52,0x21,0x18,0x60,0x80))
    def segment(name, vm, size, off, maxp, initp):
        return SEG.pack(0x19,72,name.ljust(16,b"\0"),vm,size,off,size,maxp,initp,0,0)
    commands=(
        segment(b"__TEXT",BASE,TEXT_SIZE,0,7 if writable_executable else 5,
                7 if writable_executable else 5)+
        segment(b"__DATA",BASE+DATA_OFF,DATA_SIZE,DATA_OFF,3,3)+
        segment(b"__LINKEDIT",BASE+LINKEDIT_OFF+(0x50000000 if oversized_span else 0),
                0x1000,LINKEDIT_OFF,1,1)+
        DYLD.pack(0x80000022,48,LINKEDIT_OFF,len(stream),0,0,0,0,0,0,0,0)+
        MAIN.pack(0x80000028,24,ENTRY,0))
    header=HEADER.pack(0xFEEDFACF,0x01000007,3,2,5,len(commands),0,0)
    image=bytearray(FILE_SIZE)
    image[:32+len(commands)]=header+commands
    image[ENTRY:ENTRY+6]=bytes.fromhex("B82A000000C3")
    image[ENTRY2:ENTRY2+6]=bytes.fromhex("B82B000000C3")
    struct.pack_into("<QQ",image,DATA_OFF,BASE+(0x3000 if bad_target else ENTRY),BASE+ENTRY)
    struct.pack_into("<Q",image,DATA_OFF+0x18,BASE+ENTRY2)
    image[LINKEDIT_OFF:LINKEDIT_OFF+len(stream)]=stream
    return bytes(image)

def write(output: Path):
    output.mkdir(parents=True,exist_ok=True)
    cases={"valid":build(),"bad-offset":build(bad_offset=True),
           "truncated-uleb":build(truncated=True),"bad-target":build(bad_target=True),
           "bad-protection":build(writable_executable=True),
           "oversized-span":build(oversized_span=True)}
    manifest={"schema_version":1,"kind":"synthetic-macho-multi-rebase",
      "file_size":FILE_SIZE,"apple_sdk_used":False,"cases":{}}
    for name,data in cases.items():
        filename=name+".macho"; (output/filename).write_bytes(data)
        manifest["cases"][name]={"file":filename,"size":len(data),
          "sha256":hashlib.sha256(data).hexdigest()}
    (output/"fixture-manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
    return manifest

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--output-dir",type=Path,required=True)
    args=parser.parse_args()
    print(json.dumps(write(args.output_dir),indent=2))
