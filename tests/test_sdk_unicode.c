#include <locale.h>
#include <wchar.h>
#include <uchar.h>
#include <wctype.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fenv.h>
#define CHECK(x) do { if (!(x)) return __LINE__; } while(0)
int unicode_edges(void){
    CHECK(setlocale(LC_ALL,"C.UTF-8"));
    char b[8]; char32_t v; mbstate_t s={0};
    CHECK(mbrtoc32(&v,"\xf0\x9f",2,&s)==(size_t)-2 && !mbsinit(&s));
    CHECK(mbrtoc32(&v,"\x98\x80",2,&s)==2 && v==0x1f600 && mbsinit(&s));
    const char *bad[]={"\xc0\x80","\xe0\x80\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\x80","\xc2" "A"};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++) CHECK(mbrtoc32(&v,bad[i],strlen(bad[i]),&s)==(size_t)-1 && errno==EILSEQ && mbsinit(&s));
    CHECK(c32rtomb(b,0x110000,&s)==(size_t)-1);
    CHECK(c32rtomb(b,0xd800,&s)==(size_t)-1);
    /* Round trip every valid Unicode scalar, one byte at a time. */
    for(uint32_t x=0;x<=0x10ffff;x++){
        if(x>=0xd800&&x<=0xdfff)continue;
        size_t n=c32rtomb(b,x,&s);CHECK(n>=1&&n<=4);
        for(size_t j=0;j<n;j++){size_t r=mbrtoc32(&v,b+j,1,&s);CHECK(r==(j+1<n?(size_t)-2:x?1:0));}
        CHECK(v==x&&mbsinit(&s));
    }
    const wchar_t *p=L"\u20acA";CHECK(wcsrtombs(b,&p,2,&s)==0 && *p==0x20ac);
    CHECK(wcsrtombs(b,&p,3,&s)==3 && *p=='A');CHECK(wcsrtombs(b,&p,2,&s)==1&&p==NULL);
    wchar_t w[8]=L"abc";wmemmove(w+1,w,4);CHECK(!wcscmp(w,L"aabc"));CHECK(wcsstr(w,L"bc")==w+2);
    CHECK(wcsspn(L"abc1",L"abc")==3 && wcscspn(L"abc1",L"1")==3);
    wchar_t words[]=L" a,b"; wchar_t *save=NULL; CHECK(!wcscmp(wcstok(words,L" ,",&save),L"a"));CHECK(!wcscmp(wcstok(NULL,L" ,",&save),L"b"));CHECK(!wcstok(NULL,L" ,",&save));
    CHECK(mbstowcs(NULL,"A\xe2\x82\xac",0)==2 && mbstowcs(w,"A\xe2\x82\xac",8)==2 && wcstombs(b,w,sizeof b)==4);
    CHECK(wctype("digit")&&iswctype('7',wctype("digit")));CHECK(towctrans('A',wctrans("tolower"))=='a');
    CHECK(setlocale(LC_ALL,"C"));CHECK(setlocale(LC_CTYPE,"C.UTF-8")&&MB_CUR_MAX==4);
    char mixed[20];strcpy(mixed,setlocale(LC_ALL,NULL));CHECK(setlocale(LC_ALL,"C")&&MB_CUR_MAX==1);CHECK(setlocale(LC_ALL,mixed)&&MB_CUR_MAX==4);
    CHECK(setlocale(LC_ALL,"C"));
    fenv_t env;fexcept_t f;
    CHECK(fesetenv(FE_DFL_ENV)==0 && fesetround(FE_UPWARD)==0);
    CHECK(feraiseexcept(FE_OVERFLOW|FE_INEXACT)==0 && fegetexceptflag(&f,FE_ALL_EXCEPT)==0 && f==(FE_OVERFLOW|FE_INEXACT));
    CHECK(feholdexcept(&env)==0 && fetestexcept(FE_ALL_EXCEPT)==0);
    CHECK(feraiseexcept(FE_INVALID)==0 && feupdateenv(&env)==0 && fetestexcept(FE_ALL_EXCEPT)==(FE_INVALID|FE_OVERFLOW|FE_INEXACT));
    CHECK(fegetround()==FE_UPWARD && fesetround(123)==-1);
    CHECK(fesetenv(FE_DFL_ENV)==0 && fegetround()==FE_TONEAREST);
    return 0;
}
