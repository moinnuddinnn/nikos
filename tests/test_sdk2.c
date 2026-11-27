#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "trusted_elf.h"
static uint8_t image[TRUSTED_ELF_MAX], bad[TRUSTED_ELF_MAX], data[SDK2_DATA_SIZE];
static unsigned get32(const uint8_t *p){return (unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);}
static void reject(unsigned pos,unsigned value,unsigned n){memcpy(bad,image,n);bad[pos]=value;assert(!trusted_elf_valid(bad,n));memset(data,0xa5,sizeof data);assert(!trusted_sdk2_prepare(bad,n,data,sizeof data));assert(data[0]==0xa5);}
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);unsigned n=fread(image,1,sizeof image,f);assert(feof(f));fclose(f);
 assert(trusted_elf_valid(image,n)&&sdk2_image(image));
 unsigned off=get32(image+128),files=get32(image+152),mem=get32(image+160);
 assert(mem>files&&files>0&&off+files==n);
 assert(!trusted_elf_valid(image,n-1));
 memset(data,0xa5,sizeof data);assert(trusted_sdk2_prepare(image,n,data,sizeof data));
 assert(!memcmp(data,image+off,files));for(unsigned i=files;i<sizeof data;i++)assert(!data[i]);
 memset(data,0xff,sizeof data);assert(trusted_sdk2_prepare(image,n,data,sizeof data));assert(!memcmp(data,image+off,files));for(unsigned i=files;i<sizeof data;i++)assert(!data[i]);
 assert(!trusted_sdk2_prepare(image,n,data,sizeof data-1));
 reject(68,7,n);reject(124,7,n);reject(129,0xff,n);reject(164,1,n);reject(156,1,n);reject(176,0,n);reject(24,1,n);
 reject(136,1,n);reject(56,1,n);reject(get32(image+96),1,n);
 puts("PASS: SDK v2 ELF validation, RX/RW layout, initialized data, BSS zeroing and repeated reset");return 0;
}
