#include "macho_file_reader.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void put32le(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static void put32be(uint8_t *p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static size_t make_thin(uint8_t *b){
 const char name[]="/usr/lib/libXBFixture.dylib",rp[]="@loader_path/../Frameworks";
 size_t ds=(24u+sizeof(name)+3u)&~(size_t)3u,rs=(12u+sizeof(rp)+3u)&~(size_t)3u;
 memset(b,0,256u);put32le(b,UINT32_C(0xFEEDFACF));put32le(b+4u,UINT32_C(0x01000007));
 put32le(b+16u,2u);put32le(b+20u,(uint32_t)(ds+rs));
 put32le(b+32u,0x0Cu);put32le(b+36u,(uint32_t)ds);put32le(b+40u,24u);
 memcpy(b+56u,name,sizeof(name));put32le(b+32u+ds,UINT32_C(0x8000001C));
 put32le(b+36u+ds,(uint32_t)rs);put32le(b+40u+ds,12u);memcpy(b+44u+ds,rp,sizeof(rp));
 return 32u+ds+rs;
}
static int write_file(const char *p,const uint8_t *b,size_t n){
 FILE *f=fopen(p,"wb");if(f==NULL)return 0;
 if(fwrite(b,1u,n,f)!=n){fclose(f);return 0;}return fclose(f)==0;
}
int main(int argc,char **argv){
 uint8_t thin[256],fat[1024];size_t ts,nd=0u,nr=0u;
 xb_dylib_dependency deps[4];char paths[4][XB_DYLIB_METADATA_NAME_CAPACITY];
 uint64_t off=0u,len=0u;xb_macho_file_reader_status s;
 if(argc!=3)return 10;ts=make_thin(thin);if(!write_file(argv[1],thin,ts))return 11;
 s=xb_macho_read_file_metadata(argv[1],deps,4u,&nd,paths,4u,&nr,&off,&len);
 if(s!=XB_MACHO_FILE_READER_OK||nd!=1u||nr!=1u||off!=0u||len!=ts||
 strcmp(deps[0].install_name,"/usr/lib/libXBFixture.dylib")!=0||
 strcmp(paths[0],"@loader_path/../Frameworks")!=0)return 12;
 memset(fat,0,sizeof(fat));put32be(fat,UINT32_C(0xCAFEBABE));put32be(fat+4u,2u);
 put32be(fat+8u,UINT32_C(0x0100000C));put32be(fat+16u,256u);put32be(fat+20u,64u);put32be(fat+24u,8u);
 put32be(fat+28u,UINT32_C(0x01000007));put32be(fat+36u,512u);put32be(fat+40u,(uint32_t)ts);put32be(fat+44u,8u);
 memcpy(fat+256u,thin,64u);memcpy(fat+512u,thin,ts);
 if(!write_file(argv[2],fat,512u+ts))return 13;
 nd=0u;nr=0u;s=xb_macho_read_file_metadata(argv[2],deps,4u,&nd,paths,4u,&nr,&off,&len);
 if(s!=XB_MACHO_FILE_READER_OK||nd!=1u||nr!=1u||off!=512u||len!=ts)return 14;
 nd=nr=0u;s=xb_macho_read_file_metadata(argv[2],deps,0u,&nd,paths,4u,&nr,&off,&len);
 if(s!=XB_MACHO_FILE_READER_CAPACITY_EXCEEDED||nd!=0u||nr!=0u)return 15;
 if(xb_macho_read_file_metadata("xb9-file-does-not-exist",deps,4u,&nd,paths,4u,&nr,&off,&len)!=XB_MACHO_FILE_READER_OPEN_FAILED)return 16;
 puts("XB9_29_REAL_MACHO_FILE_READER_OK");return 0;
}
