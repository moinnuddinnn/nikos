#include "mld.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static unsigned char input[4][MLD_MAX_INPUT],out[TRUSTED_ELF_MAX];
static mld_object_t obj[4];
static unsigned load(const char *p,unsigned i){FILE *f=fopen(p,"rb");assert(f);unsigned n=fread(input[i],1,sizeof input[i],f);assert(feof(f));fclose(f);obj[i]=(mld_object_t){input[i],n};return n;}
int main(int argc,char **argv){assert(argc==4);unsigned n=load(argv[1],0);load(argv[2],1);char err[128];
 unsigned size=mld_link(obj,2,out,err,sizeof err);if(!size)fprintf(stderr,"%s",err);assert(size&&trusted_elf_valid(out,size)&&sdk2_image(out));
 FILE *f=fopen(argv[3],"wb");assert(f);assert(fwrite(out,1,size,f)==size);fclose(f);
 assert(!mld_link(obj,1,out,err,sizeof err)&&strstr(err,"undefined symbol"));
 obj[2]=obj[1];assert(!mld_link(obj,3,out,err,sizeof err)&&strstr(err,"duplicate"));
 obj[0].size=20;assert(!mld_link(obj,2,out,err,sizeof err));obj[0].size=n;
 input[0][18]=0;assert(!mld_link(obj,2,out,err,sizeof err));input[0][18]=183;
 assert(mld_link(obj,2,out,err,sizeof err)==size);
 puts("PASS: ET_REL modules, symbol resolution, duplicate/undefined rejection, ELF validation");return 0;}
