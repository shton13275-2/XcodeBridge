#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define BASE UINT64_C(0x100000000)
#define FILE_SIZE 0x4000u
#define DATA_OFF 0x2000u
#define DATA_SIZE 0x1000u
#define LINKEDIT_OFF 0x3000u
#define TEXT_SIZE 0x2000u
#define ENTRY_OFF 0x1000u
#define ENTRY2_OFF 0x1010u
#define MAX_FIXUPS 8u
#pragma pack(push,1)
typedef struct {uint32_t magic;int32_t cpu,subcpu;uint32_t type,ncmds,cmdsize,flags,reserved;} H;
typedef struct {uint32_t cmd,size;} LC;
typedef struct {uint32_t cmd,size;char name[16];uint64_t vm,vmsize,fileoff,filesize;int32_t maxp,initp;uint32_t nsects,segflags;} S;
typedef struct {uint32_t cmd,size,ro,rs,bo,bs,wbo,wbs,lbo,lbs,eo,es;} D;
typedef struct {uint32_t cmd,size;uint64_t entry,stack;} M;
#pragma pack(pop)
typedef int(__cdecl *entry_fn)(void);
typedef struct {uint64_t fileoff,target;} F;
typedef enum {OK,IO,INVALID,REBASE,MAP,PROTECT} status;
static const wchar_t *sn(status s){switch(s){case OK:return L"executed";case IO:return L"io_error";case INVALID:return L"invalid_macho";case REBASE:return L"invalid_rebase";case MAP:return L"map_failed";case PROTECT:return L"protect_failed";default:return L"unknown";}}
static int uleb(const unsigned char*p,size_t n,size_t*c,uint64_t*v){
 uint64_t x=0;unsigned shift=0;
 while(*c<n&&shift<64){unsigned char b=p[(*c)++];uint64_t part=b&0x7f;
 if(shift==63&&part>1)return 0;x|=part<<shift;if(!(b&0x80)){*v=x;return 1;}shift+=7;}
 return 0;
}
static int addfix(const unsigned char*f,size_t n,const S*data,uint64_t off,F*out,size_t*count){
 uint64_t fo,p,t;
 if(*count>=MAX_FIXUPS||data->vmsize<8||off>data->vmsize-8||off>UINT64_MAX-data->fileoff)return 0;
 fo=data->fileoff+off;if(fo>n||8>n-fo)return 0;
 for(size_t i=0;i<*count;i++)if(out[i].fileoff==fo)return 0;
 memcpy(&p,f+(size_t)fo,8);if(p<BASE||p>=BASE+TEXT_SIZE)return 0;
 t=p-BASE;if(t!=ENTRY_OFF&&t!=ENTRY2_OFF)return 0;
 out[*count].fileoff=fo;out[*count].target=t;(*count)++;return 1;
}
static int parse(const unsigned char*f,size_t n,F*out,size_t*count){
 H h;S seg[3];D d={0};M m={0};size_t pos=32,end;int ns=0,hd=0,hm=0;memcpy(&h,f,32);
 if(n!=FILE_SIZE||h.magic!=0xFEEDFACF||h.cpu!=0x01000007||h.subcpu!=3||h.type!=2||h.ncmds!=5||h.cmdsize!=288||h.flags||h.reserved)return 0;
 pos=32;end=32+h.cmdsize;
 for(uint32_t i=0;i<h.ncmds;i++){LC lc;if(pos>end||end-pos<8)return 0;memcpy(&lc,f+pos,8);if(lc.size<8||lc.size>end-pos)return 0;
 if(lc.cmd==0x19){if(ns>=3||lc.size!=72)return 0;memcpy(&seg[ns++],f+pos,72);}
 else if(lc.cmd==0x80000022){if(hd||lc.size!=48)return 0;memcpy(&d,f+pos,48);hd=1;}
 else if(lc.cmd==0x80000028){if(hm||lc.size!=24)return 0;memcpy(&m,f+pos,24);hm=1;}else return 0;pos+=lc.size;}
 if(pos!=end||ns!=3||!hd||!hm)return 0;
 if(memcmp(seg[0].name,"__TEXT",6)||seg[0].vm!=BASE||seg[0].vmsize!=TEXT_SIZE||seg[0].fileoff||seg[0].filesize!=TEXT_SIZE||seg[0].maxp!=5||seg[0].initp!=5)return 0;
 if(memcmp(seg[1].name,"__DATA",6)||seg[1].vm!=BASE+DATA_OFF||seg[1].vmsize!=DATA_SIZE||seg[1].fileoff!=DATA_OFF||seg[1].filesize!=DATA_SIZE||seg[1].maxp!=3||seg[1].initp!=3)return 0;
 if(memcmp(seg[2].name,"__LINKEDIT",10)||seg[2].vm!=BASE+LINKEDIT_OFF||seg[2].vmsize!=0x1000||seg[2].fileoff!=LINKEDIT_OFF||seg[2].filesize!=0x1000||seg[2].maxp!=1||seg[2].initp!=1)return 0;
 if(d.bo||d.bs||d.wbo||d.wbs||d.lbo||d.lbs||d.eo||d.es||d.ro!=LINKEDIT_OFF||!d.rs||d.ro>n||d.rs>n-d.ro||d.rs>seg[2].filesize||m.entry!=ENTRY_OFF||m.stack)return 0;
 if(memcmp(f+ENTRY_OFF,"\xB8\x2A\0\0\0\xC3",6)||memcmp(f+ENTRY2_OFF,"\xB8\x2B\0\0\0\xC3",6))return 0;
 const unsigned char*p=f+d.ro;size_t c=0;int type=0,selected=0,done=0;uint32_t si=0;uint64_t off=0,count64=0;*count=0;
 while(c<d.rs&&!done){unsigned char b=p[c++],op=b&0xF0,imm=b&0x0F;
 switch(op){
 case 0x10:if(imm!=1||type)return 0;type=1;break;
 case 0x20:if(!type||!uleb(p,d.rs,&c,&off)||imm>=3)return 0;si=imm;selected=1;break;
 case 0x50:if(!type||!selected||!imm||imm>MAX_FIXUPS)return 0;for(unsigned i=0;i<imm;i++){if(!addfix(f,n,&seg[si],off,out,count)||off>UINT64_MAX-8)return 0;off+=8;}break;
 case 0x60:if(!type||!selected||!uleb(p,d.rs,&c,&count64)||!count64||count64>MAX_FIXUPS)return 0;for(uint64_t i=0;i<count64;i++){if(!addfix(f,n,&seg[si],off,out,count)||off>UINT64_MAX-8)return 0;off+=8;}break;
 case 0x00:if(imm||c!=d.rs||*count!=3)return 0;done=1;break;
 default:return 0;
 }}
 return done&&*count==3&&out[0].fileoff==DATA_OFF&&out[1].fileoff==DATA_OFF+8&&out[2].fileoff==DATA_OFF+0x18&&out[0].target==ENTRY_OFF&&out[1].target==ENTRY_OFF&&out[2].target==ENTRY2_OFF;
}
typedef struct {status s;int alloc,r1,r2;size_t count;} result;
static result run(const wchar_t*path){
 result r={IO,0,0,0,0};HANDLE h;DWORD got,old;LARGE_INTEGER z;unsigned char*f=NULL;void*map=NULL;F fix[MAX_FIXUPS];size_t count=0;
 h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);if(h==INVALID_HANDLE_VALUE)return r;
 if(!GetFileSizeEx(h,&z)||z.QuadPart!=FILE_SIZE){CloseHandle(h);r.s=INVALID;return r;}
 f=(unsigned char*)HeapAlloc(GetProcessHeap(),0,FILE_SIZE);if(!f){CloseHandle(h);return r;}
 if(!ReadFile(h,f,FILE_SIZE,&got,NULL)||got!=FILE_SIZE){CloseHandle(h);HeapFree(GetProcessHeap(),0,f);return r;}CloseHandle(h);
 r.s=REBASE;if(!parse(f,FILE_SIZE,fix,&count))goto done;
 r.alloc=1;map=VirtualAlloc(NULL,FILE_SIZE,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!map){r.s=MAP;goto done;}memcpy(map,f,FILE_SIZE);
 for(size_t i=0;i<count;i++){uintptr_t p=(uintptr_t)map+(uintptr_t)fix[i].target;memcpy((unsigned char*)map+fix[i].fileoff,&p,8);}
 if(!VirtualProtect(map,TEXT_SIZE,PAGE_EXECUTE_READ,&old)||!VirtualProtect((unsigned char*)map+DATA_OFF,DATA_SIZE,PAGE_READWRITE,&old)||!VirtualProtect((unsigned char*)map+LINKEDIT_OFF,0x1000,PAGE_READONLY,&old)||!FlushInstructionCache(GetCurrentProcess(),map,TEXT_SIZE)){r.s=PROTECT;goto done;}
 for(size_t i=0;i<count;i++){uintptr_t actual=0,expected=(uintptr_t)map+(uintptr_t)fix[i].target;memcpy(&actual,(unsigned char*)map+fix[i].fileoff,8);if(actual!=expected)goto done;}
 {union{void*p;entry_fn f;} fn;fn.p=(unsigned char*)map+ENTRY_OFF;r.r1=fn.f();fn.p=(unsigned char*)map+ENTRY2_OFF;r.r2=fn.f();}
 r.count=count;r.s=OK;
done:if(map)VirtualFree(map,0,MEM_RELEASE);HeapFree(GetProcessHeap(),0,f);return r;
}
int wmain(int argc,wchar_t**argv){
 if(argc!=5)return 2;result a=run(argv[1]),b=run(argv[2]),c=run(argv[3]),d=run(argv[4]);
 wprintf(L"{\"valid\":{\"status\":\"%ls\",\"return\":%d,\"second_return\":%d,\"fixups\":%llu,\"allocated\":%ls},\"bad_offset\":{\"status\":\"%ls\",\"allocated\":%ls},\"truncated\":{\"status\":\"%ls\",\"allocated\":%ls},\"bad_target\":{\"status\":\"%ls\",\"allocated\":%ls}}\n",sn(a.s),a.r1,a.r2,(unsigned long long)a.count,a.alloc?L"true":L"false",sn(b.s),b.alloc?L"true":L"false",sn(c.s),c.alloc?L"true":L"false",sn(d.s),d.alloc?L"true":L"false");
 if(a.s!=OK||a.r1!=42||a.r2!=43||a.count!=3||!a.alloc||b.s!=REBASE||b.alloc||c.s!=REBASE||c.alloc||d.s!=REBASE||d.alloc)return 1;
 wprintf(L"XB9_16_WINDOWS_MACHO_MULTI_REBASE_OK\n");return 0;
}
