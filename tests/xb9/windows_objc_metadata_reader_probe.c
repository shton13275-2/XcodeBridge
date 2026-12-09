#include "macho_file_reader.h"
#include "objc_metadata_reader.h"
#include <stdio.h>
#include <string.h>
#define FIXTURE_SIZE 4096u
#define VM_BASE UINT64_C(0x100000000)
static void put32le(uint8_t *p, uint32_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8u);
    p[2]=(uint8_t)(v>>16u); p[3]=(uint8_t)(v>>24u);
}
static void put64le(uint8_t *p, uint64_t v) {
    put32le(p,(uint32_t)v); put32le(p+4u,(uint32_t)(v>>32u));
}
static void put_name(uint8_t p[16], const char *name) {
    size_t n=strlen(name); memset(p,0,16u); if(n>16u)n=16u; memcpy(p,name,n);
}
static void put_section(uint8_t *cmd, size_t i, const char *name,
                        uint64_t address, uint64_t size, uint32_t offset) {
    uint8_t *s=cmd+72u+i*80u; put_name(s,name); put_name(s+16u,"__DATA");
    put64le(s+32u,address); put64le(s+40u,size); put32le(s+48u,offset);
    put32le(s+52u,3u);
}
static size_t make_fixture(uint8_t bytes[FIXTURE_SIZE]) {
    uint8_t *cmd; size_t cmd_size=72u+5u*80u;
    uint64_t base=VM_BASE+UINT64_C(0x500), child=VM_BASE+UINT64_C(0x540);
    memset(bytes,0,FIXTURE_SIZE);
    put32le(bytes,UINT32_C(0xFEEDFACF)); put32le(bytes+4u,UINT32_C(0x01000007));
    put32le(bytes+12u,2u); put32le(bytes+16u,1u); put32le(bytes+20u,(uint32_t)cmd_size);
    cmd=bytes+32u; put32le(cmd,UINT32_C(0x19)); put32le(cmd+4u,(uint32_t)cmd_size);
    put_name(cmd+8u,"__DATA"); put64le(cmd+24u,VM_BASE);
    put64le(cmd+32u,FIXTURE_SIZE); put64le(cmd+40u,0u);
    put64le(cmd+48u,FIXTURE_SIZE); put32le(cmd+56u,7u);
    put32le(cmd+60u,3u); put32le(cmd+64u,5u);
    put_section(cmd,0u,"__objc_classlist",VM_BASE+0x400u,16u,0x400u);
    put_section(cmd,1u,"__objc_const",VM_BASE+0x500u,0x300u,0x500u);
    put_section(cmd,2u,"__objc_methname",VM_BASE+0x900u,0x100u,0x900u);
    put_section(cmd,3u,"__objc_selrefs",VM_BASE+0xA00u,8u,0xA00u);
    put_section(cmd,4u,"__objc_methtype",VM_BASE+0xA20u,0x100u,0xA20u);
    put64le(bytes+0x400u,base); put64le(bytes+0x408u,child);
    put64le(bytes+0x500u+32u,VM_BASE+0x600u);
    put64le(bytes+0x540u+8u,base); put64le(bytes+0x540u+32u,VM_BASE+0x680u);
    put64le(bytes+0x600u+24u,VM_BASE+0x900u);
    put64le(bytes+0x600u+32u,VM_BASE+0x700u);
    put64le(bytes+0x680u+24u,VM_BASE+0x910u);
    put64le(bytes+0x680u+32u,VM_BASE+0x740u);
    put32le(bytes+0x700u,24u); put32le(bytes+0x704u,1u);
    put64le(bytes+0x708u,VM_BASE+0x930u); put64le(bytes+0x710u,VM_BASE+0xA20u);
    put64le(bytes+0x718u,VM_BASE+0xB00u);
    put32le(bytes+0x740u,UINT32_C(0x8000000C)); put32le(bytes+0x744u,1u);
    put32le(bytes+0x748u,0x2B8u); put32le(bytes+0x74Cu,0x2E4u);
    put32le(bytes+0x750u,0x3C0u);
    put64le(bytes+0xA00u,VM_BASE+0x980u);
    memcpy(bytes+0x900u,"XB9Base",sizeof("XB9Base"));
    memcpy(bytes+0x910u,"XB9Child",sizeof("XB9Child"));
    memcpy(bytes+0x930u,"baseMethod",sizeof("baseMethod"));
    memcpy(bytes+0x940u,"childIndirect",sizeof("childIndirect"));
    memcpy(bytes+0xA20u,"v@:",sizeof("v@:"));
    memcpy(bytes+0xA30u,"q@:q",sizeof("q@:q"));
    return FIXTURE_SIZE;
}
static int write_file(const char *path,const uint8_t *bytes,size_t size) {
    FILE *file=fopen(path,"wb"); if(file==NULL)return 0;
    if(fwrite(bytes,1u,size,file)!=size){(void)fclose(file);return 0;}
    return fclose(file)==0;
}
int main(int argc,char **argv) {
    uint8_t fixture[FIXTURE_SIZE]; uint8_t *slice=NULL; size_t slice_size=0u;
    size_t class_count=0u,method_count=0u;
    xb9_objc_metadata_class classes[4]; xb9_objc_metadata_method methods[4];
    xb9_objc_metadata_status status; xb_macho_file_reader_status file_status;
    if(argc!=2)return 10;
    if(!write_file(argv[1],fixture,make_fixture(fixture)))return 11;
    file_status=xb_macho_read_file_slice_for_arch(
        XB_MACHO_CPU_TYPE_X86_64,argv[1],&slice,&slice_size);
    if(file_status!=XB_MACHO_FILE_READER_OK)return 12;
    memset(classes,0,sizeof(classes)); memset(methods,0,sizeof(methods));
    status=xb9_objc_metadata_inspect_macho(slice,slice_size,classes,4u,
        &class_count,methods,4u,&method_count);
    if(status!=XB9_OBJC_METADATA_OK||class_count!=2u||method_count!=2u)return 13;
    if(strcmp(classes[0].name,"XB9Base")!=0||
       strcmp(classes[1].name,"XB9Child")!=0||
       classes[0].superclass_vm_address!=0u||
       classes[1].superclass_vm_address!=classes[0].class_vm_address)return 14;
    if(classes[0].method_count!=1u||classes[1].method_count!=1u||
       strcmp(methods[0].selector,"baseMethod")!=0||
       strcmp(methods[1].selector,"childIndirect")!=0||
       strcmp(methods[0].type_encoding,"v@:")!=0||
       strcmp(methods[1].type_encoding,"q@:q")!=0||
       methods[0].implementation_vm_address!=VM_BASE+0xB00u||
       methods[1].implementation_vm_address!=VM_BASE+0xB10u)return 15;
    classes[0].name[0]='Z'; class_count=99u; method_count=99u;
    status=xb9_objc_metadata_inspect_macho(slice,slice_size,classes,1u,
        &class_count,methods,4u,&method_count);
    if(status!=XB9_OBJC_METADATA_CAPACITY_EXCEEDED||class_count!=0u||
       method_count!=0u||classes[0].name[0]!='Z')return 16;
    put64le(fixture+0x400u,UINT64_C(0xDEADBEEF));
    status=xb9_objc_metadata_inspect_macho(fixture,sizeof(fixture),classes,4u,
        &class_count,methods,4u,&method_count);
    if(status!=XB9_OBJC_METADATA_UNSUPPORTED_FORMAT||
       class_count!=0u||method_count!=0u)return 17;
    xb_macho_free_file_slice(slice);
    puts("XB9_118_REAL_MACHO_FILE_TO_OBJC_CLASS_METHOD_METADATA_OK");
    puts("XB9_118_INHERITANCE_SELECTOR_TYPES_AND_IMP_VMADDR_OK");
    puts("XB9_118_RELATIVE_METHOD_LIST_AND_INDIRECT_SELECTOR_OK");
    puts("XB9_118_BOUNDS_CAPACITY_AND_FAIL_CLOSED_OK");
    return 0;
}
