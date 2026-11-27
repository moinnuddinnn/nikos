#include <stdio.h>
#include <assert.h>
#include "trusted_elf.h"
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);
    static unsigned char e[TRUSTED_ELF_MAX],data[SDK2_DATA_SIZE];
    unsigned n=fread(e,1,sizeof e,f);assert(feof(f));fclose(f);
    assert(trusted_elf_valid(e,n)&&sdk2_image(e)&&trusted_sdk2_prepare(e,n,data,sizeof data));
    assert(!trusted_elf_valid(e,n-1));puts("PASS: SDK file-stream executable accepted by production ELF loader");return 0;
}
