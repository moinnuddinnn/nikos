#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include <uchar.h>
#include <errno.h>
#include <fenv.h>
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
int main(void) {
    const char text[]="A\xe2\x82\xac\xf0\x9f\x98\x80";
    wchar_t w[8]; char back[16]; mbstate_t st={0};
    CHECK(MB_CUR_MAX==1);
    CHECK(mbrtowc(w,text+1,3,&st)==(size_t)-1 && errno==EILSEQ);
    CHECK(setlocale(LC_ALL,"C.UTF-8") && MB_CUR_MAX==4);
    const char *p=text;
    CHECK(mbsrtowcs(w,&p,8,&st)==3 && p==NULL);
    CHECK(wcslen(w)==3 && w[1]==0x20ac && w[2]==0x1f600);
    const wchar_t *wp=w;
    CHECK(wcsrtombs(back,&wp,sizeof back,&st)==8 && wp==NULL && strcmp(back,text)==0);
    printf("wide length=%zu; code points=%x %x %x\n",wcslen(w),(unsigned)w[0],(unsigned)w[1],(unsigned)w[2]);
    char16_t hi,lo;
    CHECK(mbrtoc16(&hi,text+4,4,&st)==4 && hi==0xd83d);
    CHECK(mbrtoc16(&lo,"",1,&st)==(size_t)-3 && lo==0xde00);
    CHECK(c16rtomb(back,hi,&st)==0 && c16rtomb(back,lo,&st)==4 && memcmp(back,text+4,4)==0);
    printf("UTF-16 pair=%x %x\n",(unsigned)hi,(unsigned)lo);
    CHECK(iswalpha(L'A') && towlower(L'A')==L'a');
    CHECK(fesetround(FE_DOWNWARD)==0 && fegetround()==FE_DOWNWARD);
    fenv_t saved; CHECK(fegetenv(&saved)==0);
    CHECK(feclearexcept(FE_ALL_EXCEPT)==0 && feraiseexcept(FE_INVALID)==0 && fetestexcept(FE_INVALID)==FE_INVALID);
    CHECK(fesetenv(&saved)==0 && !fetestexcept(FE_INVALID));
    CHECK(fesetround(FE_TONEAREST)==0);
#if defined(__aarch64__)
    /* Use explicit instructions to avoid compiler assumptions about fenv. */
    double x=1.9,y; CHECK(fesetround(FE_DOWNWARD)==0);
    __asm__ volatile("frinti %d0, %d1":"=w"(y):"w"(x));
    CHECK(y==1.0); CHECK(fesetround(FE_UPWARD)==0);
    __asm__ volatile("frinti %d0, %d1":"=w"(y):"w"(x));
    CHECK(y==2.0); CHECK(fesetround(FE_TONEAREST)==0);
    double a=1.0,b=0.0; CHECK(feclearexcept(FE_ALL_EXCEPT)==0);
    __asm__ volatile("fdiv %d0, %d1, %d2":"=w"(y):"w"(a),"w"(b));
    CHECK(fetestexcept(FE_DIVBYZERO)==FE_DIVBYZERO);
    puts("hardware rounding and divide-by-zero flag OK");
#endif
    CHECK(fesetenv(FE_DFL_ENV)==0);
    puts("Unicode and floating-point environment OK");
    return 0;
}
