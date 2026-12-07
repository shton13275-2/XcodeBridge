#include "macho_file_reader.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void put32le(uint8_t *p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }
static void put32be(uint8_t *p, uint32_t v) { p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v; }
static size_t make_thin(uint8_t *b, uint32_t cpu) {
    const char name[]="/usr/lib/libXBArmFixture.dylib";
    size_t command_size=(24u+sizeof(name)+3u)&~(size_t)3u;
    memset(b,0,256u); put32le(b,UINT32_C(0xFEEDFACF)); put32le(b+4u,cpu);
    put32le(b+12u,6u); put32le(b+16u,1u); put32le(b+20u,(uint32_t)command_size);
    put32le(b+32u,UINT32_C(0x0000000C)); put32le(b+36u,(uint32_t)command_size);
    put32le(b+40u,24u); memcpy(b+56u,name,sizeof(name));
    return 32u+command_size;
}
static int write_file(const char *path,const uint8_t *bytes,size_t size) {
    FILE *f=fopen(path,"wb"); if(f==NULL)return 0;
    if(fwrite(bytes,1u,size,f)!=size){fclose(f);return 0;} return fclose(f)==0;
}
int main(int argc,char **argv) {
    uint8_t arm[256],x86[256],fat[1024]; size_t arm_size,x86_size;
    xb_dylib_dependency deps[4]; char rpaths[4][XB_DYLIB_METADATA_NAME_CAPACITY];
    size_t dep_count=0u,rpath_count=0u; uint64_t offset=0u,size=0u;
    xb_macho_file_reader_status status;
    if(argc!=3)return 10;
    arm_size=make_thin(arm,XB_MACHO_CPU_TYPE_ARM64);
    x86_size=make_thin(x86,XB_MACHO_CPU_TYPE_X86_64);
    if(!write_file(argv[1],arm,arm_size))return 11;
    if(!write_file(argv[2],x86,x86_size))return 12;
    status=xb_macho_read_file_metadata_for_arch(XB_MACHO_CPU_TYPE_ARM64,argv[1],deps,4u,&dep_count,rpaths,4u,&rpath_count,&offset,&size);
    if(status!=XB_MACHO_FILE_READER_OK||dep_count!=1u||offset!=0u||size!=arm_size)return 13;
    dep_count=rpath_count=0u;
    status=xb_macho_read_file_metadata_for_arch(XB_MACHO_CPU_TYPE_X86_64,argv[2],deps,4u,&dep_count,rpaths,4u,&rpath_count,&offset,&size);
    if(status!=XB_MACHO_FILE_READER_OK||dep_count!=1u||offset!=0u||size!=x86_size)return 14;
    if(xb_macho_read_file_metadata_for_arch(XB_MACHO_CPU_TYPE_ARM64,argv[2],deps,4u,&dep_count,rpaths,4u,&rpath_count,&offset,&size)!=XB_MACHO_FILE_READER_ARM64_SLICE_NOT_FOUND)return 15;
    memset(fat,0,sizeof(fat)); put32be(fat,UINT32_C(0xCAFEBABE)); put32be(fat+4u,2u);
    put32be(fat+8u,XB_MACHO_CPU_TYPE_ARM64); put32be(fat+16u,256u); put32be(fat+20u,(uint32_t)arm_size); put32be(fat+24u,8u);
    put32be(fat+28u,XB_MACHO_CPU_TYPE_X86_64); put32be(fat+36u,512u); put32be(fat+40u,(uint32_t)x86_size); put32be(fat+44u,8u);
    memcpy(fat+256u,arm,arm_size); memcpy(fat+512u,x86,x86_size);
    if(!write_file("xb9-arm64-universal.macho",fat,512u+x86_size))return 16;
    dep_count=rpath_count=0u;
    status=xb_macho_read_file_metadata_for_arch(XB_MACHO_CPU_TYPE_ARM64,"xb9-arm64-universal.macho",deps,4u,&dep_count,rpaths,4u,&rpath_count,&offset,&size);
    if(status!=XB_MACHO_FILE_READER_OK||dep_count!=1u||offset!=256u||size!=arm_size)return 17;
    puts("XB9_33_ARM64_MACHO_READER_OK"); return 0;
}