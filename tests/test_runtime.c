#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "mos_runtime.h"
int main(void){
    unsigned char buf[256];mos_arena_t a;mos_arena_init(&a,buf+1,255);
    void *p=mos_arena_alloc(&a,8,16);assert(p&&((uintptr_t)p%16)==0);
    void *q=mos_arena_alloc(&a,16,32);assert(q&&((uintptr_t)q%32)==0&&(uintptr_t)q>=(uintptr_t)p+8);
    size_t before=a.used;assert(!mos_arena_alloc(&a,SIZE_MAX,8)&&a.used==before);assert(!mos_arena_alloc(&a,8,3)&&a.used==before);
    mos_arena_reset(&a);assert(mos_arena_alloc(&a,8,16)==p);mos_arena_init(&a,0,100);assert(!mos_arena_alloc(&a,1,1));
    char s[4];assert(mos_strlcpy(s,"hello",sizeof s)==5&&mos_strcmp(s,"hel")==0);assert(mos_strlen(s)==3);assert(mos_strcmp("a","b")<0);assert(mos_strlcpy(0,"hi",0)==2);
    uint32_t n=0;assert(mos_parse_u32("4294967295",&n)&&n==UINT32_MAX);assert(!mos_parse_u32("4294967296",&n)&&n==UINT32_MAX);assert(!mos_parse_u32("",&n)&&!mos_parse_u32("1x",&n));
    puts("PASS: freestanding arena alignment, exhaustion/reset, string helpers and integer overflow");return 0;
}
