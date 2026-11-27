#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
void *mos_test_memset(void *, int, size_t);
void *mos_test_memcpy(void *, const void *, size_t);
void *mos_test_memmove(void *, const void *, size_t);
int mos_test_memcmp(const void *, const void *, size_t);
int main(void) {
    unsigned char a[4098], b[4098];
    memset(a, 0x7b, sizeof(a));
    assert(mos_test_memset(a+1, 0x1ab, 4096)==a+1);
    assert(a[0]==0x7b && a[4097]==0x7b);
    for(size_t i=1;i<=4096;++i) assert(a[i]==0xab);
    assert(mos_test_memset(a, 0, 0)==a && a[0]==0x7b);
    assert(mos_test_memcpy(b,a,sizeof(a))==b);
    assert(mos_test_memcmp(a,b,sizeof(a))==0);
    b[10]=0xff; assert(mos_test_memcmp(a,b,sizeof(a))<0);
    assert(mos_test_memcmp(b,a,sizeof(a))>0);
    assert(mos_test_memcmp(a,b,0)==0);
    unsigned char c[]="abcdef";
    assert(mos_test_memmove(c+1,c,5)==c+1 && !memcmp(c,"aabcde",6));
    assert(mos_test_memmove(c,c+1,5)==c && !memcmp(c,"abcdee",6));
    assert(mos_test_memmove(c,c,6)==c && !memcmp(c,"abcdee",6));
    puts("PASS: freestanding memory primitives, bounds and overlap");
}
