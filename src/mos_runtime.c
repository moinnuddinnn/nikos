#include "mos_runtime.h"
void mos_arena_init(mos_arena_t *a, void *base, size_t cap)
{ a->base=base; a->capacity=base?cap:0; a->used=0; }
void mos_arena_reset(mos_arena_t *a) { a->used=0; }
void *mos_arena_alloc(mos_arena_t *a,size_t n,size_t align)
{
    if(!a->base || !n || !align || (align&(align-1u)) || a->used>a->capacity) return 0;
    uintptr_t pos=(uintptr_t)(a->base+a->used);
    size_t pad=(size_t)((0u-pos)&(align-1u));
    size_t avail=a->capacity-a->used;
    if(pad>avail || n>avail-pad) return 0;
    a->used+=pad;
    void *p=a->base+a->used; a->used+=n; return p;
}
size_t mos_strlen(const char *s){size_t n=0;while(s[n])++n;return n;}
int mos_strcmp(const char *a,const char *b){while(*a&&*a==*b){++a;++b;}return (unsigned char)*a-(unsigned char)*b;}
size_t mos_strlcpy(char *d,const char *s,size_t cap){size_t n=mos_strlen(s);if(cap){size_t k=n<cap-1?n:cap-1;for(size_t i=0;i<k;i++)d[i]=s[i];d[k]=0;}return n;}
bool mos_parse_u32(const char *s,uint32_t *out)
{if(!*s)return false;uint32_t n=0;while(*s){if(*s<'0'||*s>'9')return false;unsigned d=(unsigned)(*s++-'0');if(n>(UINT32_MAX-d)/10u)return false;n=n*10u+d;}*out=n;return true;}
