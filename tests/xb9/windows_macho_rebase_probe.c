#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MH_MAGIC_64 0xFEEDFACFu
#define MH_EXECUTE 2u
#define CPU_TYPE_X86_64 0x01000007
#define CPU_SUBTYPE_X86_64_ALL 3
#define LC_SEGMENT_64 0x19u
#define LC_DYLD_INFO_ONLY 0x80000022u
#define LC_MAIN 0x80000028u
#define FILE_SIZE 0x4000u
#define TEXT_SIZE 0x2000u
#define DATA_OFF 0x2000u
#define DATA_SIZE 0x1000u
#define LINKEDIT_OFF 0x3000u
#define LINKEDIT_SIZE 0x1000u
#define PREFERRED_BASE UINT64_C(0x100000000)
#define ENTRY_OFF 0x1000u
#define MAX_FILE_SIZE 0x10000u
#define REBASE_MASK 0xF0u
#define REBASE_IMM_MASK 0x0Fu
#define REBASE_DONE 0x00u
#define REBASE_SET_TYPE 0x10u
#define REBASE_SET_SEGMENT_OFFSET 0x20u
#define REBASE_DO_IMM_TIMES 0x50u
#define REBASE_TYPE_POINTER 1u
#pragma pack(push, 1)
typedef struct { uint32_t magic; int32_t cputype; int32_t cpusubtype;
 uint32_t filetype; uint32_t ncmds; uint32_t sizeofcmds; uint32_t flags;
 uint32_t reserved; } mach_header_64;
typedef struct { uint32_t cmd; uint32_t cmdsize; } load_command;
typedef struct { uint32_t cmd; uint32_t cmdsize; char segname[16];
 uint64_t vmaddr; uint64_t vmsize; uint64_t fileoff; uint64_t filesize;
 int32_t maxprot; int32_t initprot; uint32_t nsects; uint32_t flags;
} segment_command_64;
typedef struct { uint32_t cmd; uint32_t cmdsize; uint32_t rebase_off;
 uint32_t rebase_size; uint32_t bind_off; uint32_t bind_size;
 uint32_t weak_bind_off; uint32_t weak_bind_size; uint32_t lazy_bind_off;
 uint32_t lazy_bind_size; uint32_t export_off; uint32_t export_size;
} dyld_info_command;
typedef struct { uint32_t cmd; uint32_t cmdsize; uint64_t entryoff;
 uint64_t stacksize; } entry_point_command;
#pragma pack(pop)
_Static_assert(sizeof(mach_header_64)==32,"header size");
_Static_assert(sizeof(segment_command_64)==72,"segment size");
_Static_assert(sizeof(dyld_info_command)==48,"dyld info size");
_Static_assert(sizeof(entry_point_command)==24,"entry size");
typedef enum { EXECUTED, IO_ERROR, INVALID_MACHO, UNSUPPORTED_ARCH,
 INVALID_REBASE, MAP_FAILED, PROTECT_FAILED } status_t;
typedef struct { status_t status; int allocated; int returned;
 uint64_t rebased_pointer; } result_t;
typedef int(__cdecl *entry_fn)(void);
static const unsigned char entry_code[6]={0xB8,0x2A,0,0,0,0xC3};
static const wchar_t *status_name(status_t s) {
 switch(s) {
 case EXECUTED:return L"executed"; case IO_ERROR:return L"io_error";
 case INVALID_MACHO:return L"invalid_macho";
 case UNSUPPORTED_ARCH:return L"unsupported_architecture";
 case INVALID_REBASE:return L"invalid_rebase";
 case MAP_FAILED:return L"map_failed";
 case PROTECT_FAILED:return L"protect_failed";
 default:return L"unknown";
 }
}
static int read_file(const wchar_t *path,unsigned char **bytes,size_t *size) {
 HANDLE h=INVALID_HANDLE_VALUE; LARGE_INTEGER length; DWORD got=0;
 unsigned char *buffer=NULL; int ok=0;
 *bytes=NULL; *size=0;
 h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,
               FILE_ATTRIBUTE_NORMAL,NULL);
 if(h==INVALID_HANDLE_VALUE)return 0;
 if(!GetFileSizeEx(h,&length)||length.QuadPart<=0||
    length.QuadPart>(LONGLONG)MAX_FILE_SIZE)goto done;
 buffer=(unsigned char *)HeapAlloc(GetProcessHeap(),0,(SIZE_T)length.QuadPart);
 if(!buffer)goto done;
 if(!ReadFile(h,buffer,(DWORD)length.QuadPart,&got,NULL)||
    got!=(DWORD)length.QuadPart)goto done;
 *bytes=buffer; *size=(size_t)length.QuadPart; buffer=NULL; ok=1;
done:
 if(buffer)HeapFree(GetProcessHeap(),0,buffer);
 CloseHandle(h); return ok;
}
static int read_uleb(const unsigned char *p,size_t n,size_t *cursor,uint64_t *value) {
 uint64_t v=0; unsigned int shift=0;
 while(*cursor<n&&shift<64) {
  unsigned char b=p[(*cursor)++]; uint64_t part=(uint64_t)(b&0x7Fu);
  if(shift==63&&part>1u)return 0;
  v|=part<<shift;
  if(!(b&0x80u)){*value=v;return 1;}
  shift+=7;
 }
 return 0;
}
static int validate_rebase(const unsigned char *file,size_t file_size,
 const segment_command_64 seg[3],const dyld_info_command *dyld,
 uint64_t *fixup_file_offset,uint64_t *preferred_pointer) {
 const unsigned char *p; size_t cursor=0;
 int type_set=0,segment_set=0,fixup_done=0,stream_done=0;
 uint32_t segment_index=0; uint64_t segment_offset=0,pointer=0;
 if(!dyld->rebase_size||dyld->rebase_off>file_size||
    dyld->rebase_size>file_size-dyld->rebase_off||
    dyld->rebase_off!=LINKEDIT_OFF||
    dyld->rebase_off<seg[2].fileoff||
    dyld->rebase_size>seg[2].filesize)return 0;
 p=file+dyld->rebase_off;
 while(cursor<dyld->rebase_size&&!stream_done) {
  unsigned char byte=p[cursor++],op=byte&REBASE_MASK,imm=byte&REBASE_IMM_MASK;
  switch(op) {
  case REBASE_SET_TYPE:
   if(imm!=REBASE_TYPE_POINTER||type_set)return 0;
   type_set=1; break;
  case REBASE_SET_SEGMENT_OFFSET:
   if(segment_set||imm>=3u||
      !read_uleb(p,dyld->rebase_size,&cursor,&segment_offset))return 0;
   segment_index=imm; segment_set=1; break;
  case REBASE_DO_IMM_TIMES:
   if(!type_set||!segment_set||fixup_done||imm!=1u||segment_index!=1u)return 0;
   if(seg[segment_index].vmsize<sizeof(uint64_t)||
      segment_offset>seg[segment_index].vmsize-sizeof(uint64_t)||
      seg[segment_index].fileoff>file_size||
      segment_offset>UINT64_MAX-seg[segment_index].fileoff)return 0;
   *fixup_file_offset=seg[segment_index].fileoff+segment_offset;
   if(*fixup_file_offset>file_size||
      sizeof(uint64_t)>file_size-*fixup_file_offset)return 0;
   memcpy(&pointer,file+(size_t)*fixup_file_offset,sizeof(pointer));
   if(pointer!=PREFERRED_BASE+ENTRY_OFF)return 0;
   *preferred_pointer=pointer; fixup_done=1; break;
  case REBASE_DONE:
   if(imm||!fixup_done||cursor!=dyld->rebase_size)return 0;
   stream_done=1; break;
  default:return 0;
  }
 }
 return stream_done&&fixup_done;
}
static result_t run_fixture(const wchar_t *path) {
 result_t r={IO_ERROR,0,0,0}; unsigned char *file=NULL; size_t file_size=0;
 size_t command_pos,command_end; mach_header_64 header;
 segment_command_64 seg[3]; dyld_info_command dyld; entry_point_command entry;
 int seg_count=0,have_dyld=0,have_entry=0;
 uint64_t fixup_offset=0,preferred_pointer=0; void *mapped=NULL;
 DWORD old_protect=0; union {void *object;entry_fn function;} callable;
 memset(&header,0,sizeof(header));memset(seg,0,sizeof(seg));
 memset(&dyld,0,sizeof(dyld));memset(&entry,0,sizeof(entry));callable.object=NULL;
 if(!read_file(path,&file,&file_size))return r;
 r.status=INVALID_MACHO;
 if(file_size!=FILE_SIZE)goto done;
 memcpy(&header,file,sizeof(header));
 if(header.magic!=MH_MAGIC_64||header.filetype!=MH_EXECUTE||
    header.flags||header.reserved||header.ncmds!=5||header.sizeofcmds!=288)goto done;
 if(header.cputype!=CPU_TYPE_X86_64||header.cpusubtype!=CPU_SUBTYPE_X86_64_ALL) {
  r.status=UNSUPPORTED_ARCH;goto done;
 }
 command_pos=sizeof(header);command_end=command_pos+header.sizeofcmds;
 if(command_end>file_size)goto done;
 for(uint32_t i=0;i<header.ncmds;++i) {
  load_command lc;
  if(command_pos>command_end||command_end-command_pos<sizeof(lc))goto done;
  memcpy(&lc,file+command_pos,sizeof(lc));
  if(lc.cmdsize<sizeof(lc)||lc.cmdsize>command_end-command_pos)goto done;
  if(lc.cmd==LC_SEGMENT_64) {
   if(seg_count>=3||lc.cmdsize!=sizeof(segment_command_64))goto done;
   memcpy(&seg[seg_count++],file+command_pos,sizeof(segment_command_64));
  } else if(lc.cmd==LC_DYLD_INFO_ONLY) {
   if(have_dyld||lc.cmdsize!=sizeof(dyld_info_command))goto done;
   memcpy(&dyld,file+command_pos,sizeof(dyld));have_dyld=1;
  } else if(lc.cmd==LC_MAIN) {
   if(have_entry||lc.cmdsize!=sizeof(entry_point_command))goto done;
   memcpy(&entry,file+command_pos,sizeof(entry));have_entry=1;
  } else goto done;
  command_pos+=lc.cmdsize;
 }
 if(command_pos!=command_end||seg_count!=3||!have_dyld||!have_entry)goto done;
 if(memcmp(seg[0].segname,"__TEXT",6)||seg[0].vmaddr!=PREFERRED_BASE||
    seg[0].vmsize!=TEXT_SIZE||seg[0].fileoff||seg[0].filesize!=TEXT_SIZE||
    seg[0].maxprot!=5||seg[0].initprot!=5||seg[0].nsects)goto done;
 if(memcmp(seg[1].segname,"__DATA",6)||
    seg[1].vmaddr!=PREFERRED_BASE+DATA_OFF||seg[1].vmsize!=DATA_SIZE||
    seg[1].fileoff!=DATA_OFF||seg[1].filesize!=DATA_SIZE||
    seg[1].maxprot!=3||seg[1].initprot!=3||seg[1].nsects)goto done;
 if(memcmp(seg[2].segname,"__LINKEDIT",10)||
    seg[2].vmaddr!=PREFERRED_BASE+LINKEDIT_OFF||
    seg[2].vmsize!=LINKEDIT_SIZE||seg[2].fileoff!=LINKEDIT_OFF||
    seg[2].filesize!=LINKEDIT_SIZE||seg[2].maxprot!=1||
    seg[2].initprot!=1||seg[2].nsects)goto done;
 if(dyld.bind_off||dyld.bind_size||dyld.weak_bind_off||dyld.weak_bind_size||
    dyld.lazy_bind_off||dyld.lazy_bind_size||dyld.export_off||dyld.export_size)goto done;
 if(entry.entryoff!=ENTRY_OFF||entry.stacksize||
    memcmp(file+ENTRY_OFF,entry_code,sizeof(entry_code)))goto done;
 r.status=INVALID_REBASE;
 if(!validate_rebase(file,file_size,seg,&dyld,&fixup_offset,&preferred_pointer))goto done;
 r.allocated=1;
 mapped=VirtualAlloc(NULL,FILE_SIZE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
 if(!mapped){r.status=MAP_FAILED;goto done;}
 memcpy(mapped,file,file_size);
 {
  uint64_t target_offset=preferred_pointer-PREFERRED_BASE;
  uintptr_t relocated=(uintptr_t)mapped+(uintptr_t)target_offset;
  memcpy((unsigned char *)mapped+(size_t)fixup_offset,&relocated,sizeof(relocated));
  r.rebased_pointer=(uint64_t)relocated;
 }
 if(!VirtualProtect(mapped,TEXT_SIZE,PAGE_EXECUTE_READ,&old_protect)||
    !VirtualProtect((unsigned char *)mapped+DATA_OFF,DATA_SIZE,PAGE_READWRITE,&old_protect)||
    !VirtualProtect((unsigned char *)mapped+LINKEDIT_OFF,LINKEDIT_SIZE,PAGE_READONLY,&old_protect)||
    !FlushInstructionCache(GetCurrentProcess(),mapped,TEXT_SIZE)) {
  r.status=PROTECT_FAILED;goto done;
 }
 {
  uintptr_t actual=0,expected=(uintptr_t)mapped+ENTRY_OFF;
  memcpy(&actual,(unsigned char *)mapped+(size_t)fixup_offset,sizeof(actual));
  if(actual!=expected){r.status=INVALID_REBASE;goto done;}
 }
 callable.object=(unsigned char *)mapped+ENTRY_OFF;
 r.returned=callable.function();r.status=EXECUTED;
done:
 if(mapped)VirtualFree(mapped,0,MEM_RELEASE);
 if(file)HeapFree(GetProcessHeap(),0,file);
 return r;
}
int wmain(int argc,wchar_t **argv) {
 result_t valid,bad_offset,truncated;
 if(argc!=4) {
  fwprintf(stderr,L"usage: windows_macho_rebase_probe.exe <valid> <bad-offset> <truncated-uleb>\n");
  return 2;
 }
 valid=run_fixture(argv[1]);bad_offset=run_fixture(argv[2]);truncated=run_fixture(argv[3]);
 wprintf(L"{\"valid\":{\"status\":\"%ls\",\"return\":%d,\"allocation_attempted\":%ls,"
  L"\"rebased_pointer\":\"0x%llx\"},\"bad_offset\":{\"status\":\"%ls\","
  L"\"allocation_attempted\":%ls},\"truncated_uleb\":{\"status\":\"%ls\","
  L"\"allocation_attempted\":%ls}}\n",status_name(valid.status),valid.returned,
  valid.allocated?L"true":L"false",(unsigned long long)valid.rebased_pointer,
  status_name(bad_offset.status),bad_offset.allocated?L"true":L"false",
  status_name(truncated.status),truncated.allocated?L"true":L"false");
 if(valid.status!=EXECUTED||valid.returned!=42||!valid.allocated||
    bad_offset.status!=INVALID_REBASE||bad_offset.allocated||
    truncated.status!=INVALID_REBASE||truncated.allocated) {
  fwprintf(stderr,L"FAIL: controlled Mach-O rebase expectations were not met\n");return 1;
 }
 wprintf(L"XB9_15_WINDOWS_MACHO_REBASE_OK\n");return 0;
}
