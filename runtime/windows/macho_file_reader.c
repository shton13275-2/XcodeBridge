#include "macho_file_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#define XB_MH_CIGAM_64 UINT32_C(0xCFFAEDFE)
#define XB_FAT_MAGIC UINT32_C(0xCAFEBABE)
#define XB_FAT_MAGIC_64 UINT32_C(0xCAFEBABF)
#define XB_FAT_HEADER_SIZE 8u
#define XB_FAT_ARCH_SIZE 20u
#define XB_FAT_ARCH_64_SIZE 32u
static uint32_t xb_read_le32(const uint8_t *p) {
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static uint32_t xb_read_be32(const uint8_t *p) {
 return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|(uint32_t)p[3];
}
static uint64_t xb_read_be64(const uint8_t *p) {
 return ((uint64_t)xb_read_be32(p)<<32)|(uint64_t)xb_read_be32(p+4u);
}
static int xb_file_range(size_t total,uint64_t offset,uint64_t length) {
 return offset<=(uint64_t)total && length<=(uint64_t)total-offset;
}
static xb_macho_file_reader_status xb_read_all(const char *path,uint8_t **out,size_t *size_out) {
#ifdef _WIN32
 WCHAR wide_path[32768]; HANDLE h; LARGE_INTEGER size; DWORD type; BY_HANDLE_FILE_INFORMATION info;
 uint8_t *bytes; size_t offset=0u; int converted;
 converted=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide_path,
                               (int)(sizeof(wide_path)/sizeof(wide_path[0])));
 if(converted==0) return XB_MACHO_FILE_READER_INVALID_ARGUMENT;
 h=CreateFileW(wide_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
               FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,NULL);
 if(h==INVALID_HANDLE_VALUE) return XB_MACHO_FILE_READER_OPEN_FAILED;
 type=GetFileType(h);
 if(type!=FILE_TYPE_DISK || !GetFileInformationByHandle(h,&info) ||
    (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)!=0u ||
    !GetFileSizeEx(h,&size) || size.QuadPart<0) {
  CloseHandle(h); return XB_MACHO_FILE_READER_NOT_REGULAR;
 }
 if((uint64_t)size.QuadPart>XB_MACHO_FILE_MAX_BYTES ||
    (uint64_t)size.QuadPart>(uint64_t)SIZE_MAX) {
  CloseHandle(h); return XB_MACHO_FILE_READER_TOO_LARGE;
 }
 bytes=(uint8_t *)malloc((size_t)size.QuadPart);
 if(bytes==NULL && size.QuadPart!=0) { CloseHandle(h); return XB_MACHO_FILE_READER_READ_FAILED; }
 while(offset<(size_t)size.QuadPart) {
  size_t remain=(size_t)size.QuadPart-offset;
  DWORD request=(DWORD)(remain>(size_t)0x40000000u?(size_t)0x40000000u:remain);
  DWORD received=0u;
  if(!ReadFile(h,bytes+offset,request,&received,NULL)||received==0u) {
   free(bytes); CloseHandle(h); return XB_MACHO_FILE_READER_READ_FAILED;
  }
  offset+=(size_t)received;
 }
 CloseHandle(h); *out=bytes; *size_out=(size_t)size.QuadPart;
 return XB_MACHO_FILE_READER_OK;
#else
 FILE *f; long end; size_t size; uint8_t *bytes;
 f=fopen(path,"rb"); if(f==NULL) return XB_MACHO_FILE_READER_OPEN_FAILED;
 if(fseek(f,0L,SEEK_END)!=0||(end=ftell(f))<0L||fseek(f,0L,SEEK_SET)!=0) {
  fclose(f); return XB_MACHO_FILE_READER_READ_FAILED;
 }
 size=(size_t)end;
 if((long)size!=end||size>XB_MACHO_FILE_MAX_BYTES) {
  fclose(f); return XB_MACHO_FILE_READER_TOO_LARGE;
 }
 bytes=(uint8_t *)malloc(size);
 if(bytes==NULL&&size!=0u) { fclose(f); return XB_MACHO_FILE_READER_READ_FAILED; }
 if(size!=0u&&fread(bytes,1u,size,f)!=size) {
  free(bytes); fclose(f); return XB_MACHO_FILE_READER_READ_FAILED;
 }
 if(fclose(f)!=0) { free(bytes); return XB_MACHO_FILE_READER_READ_FAILED; }
 *out=bytes; *size_out=size; return XB_MACHO_FILE_READER_OK;
#endif
}
static xb_macho_file_reader_status xb_select_slice(const uint8_t *b,size_t n,
 uint32_t requested_cpu,size_t *off,size_t *len) {
 uint32_t magic,count,i; size_t es,table,chosen_off=0u,chosen_len=0u,found=0u;
 if(n<4u) return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
 magic=xb_read_be32(b);
 if(magic==XB_MH_CIGAM_64) {
  if(n<8u||xb_read_le32(b+4u)!=requested_cpu)
   return requested_cpu==XB_MACHO_CPU_TYPE_ARM64?XB_MACHO_FILE_READER_ARM64_SLICE_NOT_FOUND:XB_MACHO_FILE_READER_X86_64_SLICE_NOT_FOUND;
  *off=0u; *len=n; return XB_MACHO_FILE_READER_OK;
 }
 if(magic!=XB_FAT_MAGIC&&magic!=XB_FAT_MAGIC_64) return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
 if(n<XB_FAT_HEADER_SIZE) return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
 count=xb_read_be32(b+4u); es=magic==XB_FAT_MAGIC?XB_FAT_ARCH_SIZE:XB_FAT_ARCH_64_SIZE;
 if(count==0u||count>XB_MACHO_FAT_MAX_ARCHITECTURES||(size_t)count>SIZE_MAX/es)
  return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
 table=(size_t)count*es;
 if(!xb_file_range(n,XB_FAT_HEADER_SIZE,table)) return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
 for(i=0u;i<count;++i) {
  const uint8_t *e=b+XB_FAT_HEADER_SIZE+(size_t)i*es;
  uint32_t cpu=xb_read_be32(e),align; uint64_t pos,sz;
  if(magic==XB_FAT_MAGIC) { pos=xb_read_be32(e+8u); sz=xb_read_be32(e+12u); align=xb_read_be32(e+16u); }
  else { pos=xb_read_be64(e+8u); sz=xb_read_be64(e+16u); align=xb_read_be32(e+24u); }
  if(align>63u||(align!=0u&&(pos&((UINT64_C(1)<<align)-1u))!=0u)||sz==0u||!xb_file_range(n,pos,sz))
   return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
  if(cpu==requested_cpu) {
   if(++found!=1u||pos>(uint64_t)SIZE_MAX||sz>(uint64_t)SIZE_MAX) return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
   chosen_off=(size_t)pos; chosen_len=(size_t)sz;
  }
 }
 if(found==0u) return requested_cpu==XB_MACHO_CPU_TYPE_ARM64?XB_MACHO_FILE_READER_ARM64_SLICE_NOT_FOUND:XB_MACHO_FILE_READER_X86_64_SLICE_NOT_FOUND;
 if(chosen_off<XB_FAT_HEADER_SIZE+table) return XB_MACHO_FILE_READER_MALFORMED_CONTAINER;
 *off=chosen_off; *len=chosen_len; return XB_MACHO_FILE_READER_OK;
}
xb_macho_file_reader_status xb_macho_read_file_slice_for_arch(
 uint32_t requested_cpu_type,const char *path,
 uint8_t **out_slice_bytes,size_t *out_slice_size) {
 uint8_t *file_bytes=NULL,*slice_bytes=NULL;
 size_t file_size=0u,offset=0u,length=0u;
 xb_macho_file_reader_status status;
 if(out_slice_bytes==NULL||out_slice_size==NULL)
  return XB_MACHO_FILE_READER_INVALID_ARGUMENT;
 *out_slice_bytes=NULL; *out_slice_size=0u;
 if((requested_cpu_type!=XB_MACHO_CPU_TYPE_X86_64&&
     requested_cpu_type!=XB_MACHO_CPU_TYPE_ARM64)||
    path==NULL||path[0]=='\0')
  return XB_MACHO_FILE_READER_INVALID_ARGUMENT;
 status=xb_read_all(path,&file_bytes,&file_size);
 if(status!=XB_MACHO_FILE_READER_OK) return status;
 status=xb_select_slice(file_bytes,file_size,requested_cpu_type,&offset,&length);
 if(status!=XB_MACHO_FILE_READER_OK) {
  free(file_bytes); return status;
 }
 slice_bytes=(uint8_t *)malloc(length);
 if(slice_bytes==NULL) {
  free(file_bytes); return XB_MACHO_FILE_READER_READ_FAILED;
 }
 memcpy(slice_bytes,file_bytes+offset,length);
 free(file_bytes);
 *out_slice_bytes=slice_bytes;
 *out_slice_size=length;
 return XB_MACHO_FILE_READER_OK;
}
void xb_macho_free_file_slice(uint8_t *slice_bytes) {
 free(slice_bytes);
}
xb_macho_file_reader_status xb_macho_read_file_metadata_for_arch(
 uint32_t requested_cpu_type,const char *path,xb_dylib_dependency *deps,size_t dep_cap,size_t *dep_count,
 char (*rpaths)[XB_DYLIB_METADATA_NAME_CAPACITY],size_t rpath_cap,size_t *rpath_count,
 uint64_t *slice_off,uint64_t *slice_size) {
 uint8_t *bytes=NULL; size_t file_size=0u,off=0u,len=0u;
 xb_dylib_dependency staged_deps[XB_DYLIB_METADATA_MAX_DEPENDENCIES];
 char staged_paths[XB_DYLIB_METADATA_MAX_RPATHS][XB_DYLIB_METADATA_NAME_CAPACITY];
 size_t nd=0u,nr=0u; xb_macho_file_reader_status status; xb_dylib_metadata_status ms;
 if(dep_count==NULL||rpath_count==NULL||slice_off==NULL||slice_size==NULL) return XB_MACHO_FILE_READER_INVALID_ARGUMENT;
 *dep_count=0u; *rpath_count=0u;
 if((requested_cpu_type!=XB_MACHO_CPU_TYPE_X86_64&&requested_cpu_type!=XB_MACHO_CPU_TYPE_ARM64)||
    path==NULL||path[0]=='\0'||(dep_cap!=0u&&deps==NULL)||(rpath_cap!=0u&&rpaths==NULL))
  return XB_MACHO_FILE_READER_INVALID_ARGUMENT;
 status=xb_read_all(path,&bytes,&file_size); if(status!=XB_MACHO_FILE_READER_OK) return status;
 status=xb_select_slice(bytes,file_size,requested_cpu_type,&off,&len);
 if(status!=XB_MACHO_FILE_READER_OK) { free(bytes); return status; }
 ms=xb_macho_inspect_dylib_metadata(bytes+off,len,staged_deps,XB_DYLIB_METADATA_MAX_DEPENDENCIES,&nd);
 if(ms==XB_DYLIB_METADATA_OK) ms=xb_macho_inspect_rpaths(bytes+off,len,staged_paths,XB_DYLIB_METADATA_MAX_RPATHS,&nr);
 free(bytes);
 if(ms==XB_DYLIB_METADATA_CAPACITY_EXCEEDED) return XB_MACHO_FILE_READER_CAPACITY_EXCEEDED;
 if(ms!=XB_DYLIB_METADATA_OK) return XB_MACHO_FILE_READER_METADATA_FAILED;
 if(nd>dep_cap||nr>rpath_cap) return XB_MACHO_FILE_READER_CAPACITY_EXCEEDED;
 if(nd!=0u) memcpy(deps,staged_deps,nd*sizeof(staged_deps[0]));
 if(nr!=0u) memcpy(rpaths,staged_paths,nr*sizeof(staged_paths[0]));
 *dep_count=nd; *rpath_count=nr; *slice_off=(uint64_t)off; *slice_size=(uint64_t)len;
 return XB_MACHO_FILE_READER_OK;
}
xb_macho_file_reader_status xb_macho_read_file_metadata(
 const char *path,xb_dylib_dependency *deps,size_t dep_cap,size_t *dep_count,
 char (*rpaths)[XB_DYLIB_METADATA_NAME_CAPACITY],size_t rpath_cap,size_t *rpath_count,
 uint64_t *slice_off,uint64_t *slice_size) {
 return xb_macho_read_file_metadata_for_arch(XB_MACHO_CPU_TYPE_X86_64,path,deps,dep_cap,dep_count,
  rpaths,rpath_cap,rpath_count,slice_off,slice_size);
}
const char *xb_macho_file_reader_status_name(xb_macho_file_reader_status s) {
 switch(s) {
 case XB_MACHO_FILE_READER_OK:return "ok";
 case XB_MACHO_FILE_READER_INVALID_ARGUMENT:return "invalid_argument";
 case XB_MACHO_FILE_READER_OPEN_FAILED:return "open_failed";
 case XB_MACHO_FILE_READER_NOT_REGULAR:return "not_regular";
 case XB_MACHO_FILE_READER_TOO_LARGE:return "too_large";
 case XB_MACHO_FILE_READER_READ_FAILED:return "read_failed";
 case XB_MACHO_FILE_READER_MALFORMED_CONTAINER:return "malformed_container";
 case XB_MACHO_FILE_READER_X86_64_SLICE_NOT_FOUND:return "x86_64_slice_not_found";
 case XB_MACHO_FILE_READER_ARM64_SLICE_NOT_FOUND:return "arm64_slice_not_found";
 case XB_MACHO_FILE_READER_METADATA_FAILED:return "metadata_failed";
 case XB_MACHO_FILE_READER_CAPACITY_EXCEEDED:return "capacity_exceeded";
 default:return "unknown";
 }
}
