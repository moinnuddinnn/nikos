/* Wide string and restartable Unicode conversion, C and C.UTF-8 locales. */
#include <wchar.h>
#include <uchar.h>
#include <wctype.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
extern int mos_utf8_locale(void);
static void reset(mbstate_t *s){*s=(mbstate_t){0};}
static size_t bad(mbstate_t *s){reset(s);errno=EILSEQ;return (size_t)-1;}
int mbsinit(const mbstate_t *s){return !s||(!s->remaining&&!s->surrogate);}
static size_t decode(uint32_t *out,const char *str,size_t n,mbstate_t *s){
 if(!str){str="";n=1;out=NULL;}
 if(s->surrogate)return bad(s);
 if(!n)return (size_t)-2;
 size_t i=0;
 if(!s->remaining){unsigned c=(unsigned char)str[i++];
  if(c<128){if(out)*out=c;return c?1:0;}
  if(!mos_utf8_locale())return bad(s);
  if(c>=0xc2&&c<=0xdf){s->value=c&31;s->remaining=1;s->minimum=0x80;}
  else if(c>=0xe0&&c<=0xef){s->value=c&15;s->remaining=2;s->minimum=0x800;}
  else if(c>=0xf0&&c<=0xf4){s->value=c&7;s->remaining=3;s->minimum=0x10000;}
  else return bad(s);
 }
 while(s->remaining && i<n){unsigned c=(unsigned char)str[i++];if((c&0xc0)!=0x80)return bad(s);
  /* Reject impossible prefixes immediately, even on partial input. */
  if(s->minimum==0x800 && s->remaining==2 && ((s->value==0&&c<0xa0)||(s->value==13&&c>=0xa0)))return bad(s);
  if(s->minimum==0x10000 && s->remaining==3 && ((s->value==0&&c<0x90)||(s->value==4&&c>=0x90)))return bad(s);
  s->value=(s->value<<6)|(c&63);s->remaining--;
 }
 if(s->remaining)return (size_t)-2;
 uint32_t v=s->value;if(v<s->minimum||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return bad(s);
 reset(s);if(out)*out=v;return i;
}
static size_t encode(char *out,uint32_t v,mbstate_t *s){
 if(!out){reset(s);return 1;}
 if(!mbsinit(s))return bad(s);
 if(v<128){out[0]=(char)v;return 1;}
 if(!mos_utf8_locale()||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return bad(s);
 if(v<0x800){out[0]=(char)(0xc0|(v>>6));out[1]=(char)(0x80|(v&63));return 2;}
 if(v<0x10000){out[0]=(char)(0xe0|(v>>12));out[1]=(char)(0x80|((v>>6)&63));out[2]=(char)(0x80|(v&63));return 3;}
 out[0]=(char)(0xf0|(v>>18));out[1]=(char)(0x80|((v>>12)&63));out[2]=(char)(0x80|((v>>6)&63));out[3]=(char)(0x80|(v&63));return 4;
}
size_t mbrtowc(wchar_t *restrict out,const char *restrict str,size_t n,mbstate_t *restrict s){static mbstate_t internal;uint32_t v=0;size_t r=decode(&v,str,n,s?s:&internal);if(str&&out&&r!=(size_t)-1&&r!=(size_t)-2)*out=(wchar_t)v;return r;}
size_t mbrlen(const char *restrict str,size_t n,mbstate_t *restrict s){static mbstate_t internal;return decode(NULL,str,n,s?s:&internal);}
size_t wcrtomb(char *restrict out,wchar_t v,mbstate_t *restrict s){static mbstate_t internal;return encode(out,(uint32_t)v,s?s:&internal);}
size_t mbrtoc32(char32_t *restrict out,const char *restrict str,size_t n,mbstate_t *restrict s){static mbstate_t internal;uint32_t v=0;size_t r=decode(&v,str,n,s?s:&internal);if(str&&out&&r!=(size_t)-1&&r!=(size_t)-2)*out=(char32_t)v;return r;}
size_t c32rtomb(char *restrict out,char32_t v,mbstate_t *restrict s){static mbstate_t internal;return encode(out,v,s?s:&internal);}
size_t mbrtoc16(char16_t *restrict out,const char *restrict str,size_t n,mbstate_t *restrict s){static mbstate_t internal;if(!s)s=&internal;if(!str){out=NULL;str="";n=1;}
 if(s->surrogate){if(out)*out=s->surrogate;s->surrogate=0;return (size_t)-3;}
 uint32_t v=0;size_t r=decode(&v,str,n,s);if(r==(size_t)-1||r==(size_t)-2)return r;
 if(v>0xffff){v-=0x10000;s->surrogate=(uint16_t)(0xdc00|(v&1023));v=0xd800|(v>>10);}if(out)*out=(char16_t)v;return r;}
size_t c16rtomb(char *restrict out,char16_t v,mbstate_t *restrict s){static mbstate_t internal;if(!s)s=&internal;if(!out){if(!mbsinit(s))return bad(s);return 1;}
 if(s->surrogate){uint32_t hi=s->surrogate;s->surrogate=0;if(v<0xdc00||v>0xdfff)return bad(s);return encode(out,0x10000+((hi-0xd800)<<10)+(v-0xdc00),s);}
 if(v>=0xd800&&v<=0xdbff){s->surrogate=v;return 0;}return encode(out,v,s);}
size_t mbsrtowcs(wchar_t *restrict out,const char **restrict src,size_t n,mbstate_t *restrict s){static mbstate_t internal;if(!s)s=&internal;mbstate_t copy=*s;mbstate_t *st=out?s:&copy;const char *p=*src;size_t count=0;while(!out||count<n){uint32_t v;size_t avail=0;while(avail<4){if(!p[avail++])break;}size_t r=decode(&v,p,avail,st);if(r==(size_t)-1||r==(size_t)-2){if(out)*src=p;return (size_t)-1;}if(!r){if(out){out[count]=0;*src=NULL;}return count;}if(out)out[count]=(wchar_t)v;count++;p+=r;}*src=p;return count;}
size_t wcsrtombs(char *restrict out,const wchar_t **restrict src,size_t n,mbstate_t *restrict s){static mbstate_t internal;if(!s)s=&internal;mbstate_t copy=*s;mbstate_t *st=out?s:&copy;const wchar_t *p=*src;size_t count=0;while(!out||count<n){char b[4];size_t r=encode(b,(uint32_t)*p,st);if(r==(size_t)-1){if(out)*src=p;return r;}if(out&&r>n-count)break;if(out)memcpy(out+count,b,r);if(!*p){if(out)*src=NULL;return count;}count+=r;p++;}*src=p;return count;}
wint_t btowc(int c){return c>=0&&c<128?(wint_t)c:WEOF;}
int wctob(wint_t c){return c<128?(int)c:EOF;}
size_t wcslen(const wchar_t *s){const wchar_t *p=s;while(*p)p++;return (size_t)(p-s);}
int wcscmp(const wchar_t *a,const wchar_t *b){while(*a&&*a==*b){a++;b++;}return (*a>*b)-(*a<*b);}
int wcsncmp(const wchar_t *a,const wchar_t *b,size_t n){while(n&&*a&&*a==*b){a++;b++;n--;}return n?(*a>*b)-(*a<*b):0;}
wchar_t *wcscpy(wchar_t *restrict d,const wchar_t *restrict s){wchar_t *p=d;while((*p++=*s++)){}return d;}
wchar_t *wcsncpy(wchar_t *restrict d,const wchar_t *restrict s,size_t n){size_t i=0;while(i<n&&s[i]){d[i]=s[i];i++;}while(i<n)d[i++]=0;return d;}
wchar_t *wcscat(wchar_t *restrict d,const wchar_t *restrict s){wcscpy(d+wcslen(d),s);return d;}
wchar_t *wcsncat(wchar_t *restrict d,const wchar_t *restrict s,size_t n){wchar_t *p=d+wcslen(d);while(n--&&*s)*p++=*s++;*p=0;return d;}
wchar_t *wcschr(const wchar_t *s,wchar_t c){do{if(*s==c)return (wchar_t *)s;}while(*s++);return NULL;}
wchar_t *wcsrchr(const wchar_t *s,wchar_t c){const wchar_t *p=NULL;do{if(*s==c)p=s;}while(*s++);return (wchar_t *)p;}
wchar_t *wcsstr(const wchar_t *s,const wchar_t *t){size_t n=wcslen(t);if(!n)return (wchar_t *)s;for(;*s;s++)if(!wcsncmp(s,t,n))return (wchar_t *)s;return NULL;}
wchar_t *wmemcpy(wchar_t *restrict d,const wchar_t *restrict s,size_t n){for(size_t i=0;i<n;i++)d[i]=s[i];return d;}
wchar_t *wmemmove(wchar_t *d,const wchar_t *s,size_t n){return memmove(d,s,n*sizeof *d);}
wchar_t *wmemset(wchar_t *d,wchar_t c,size_t n){for(size_t i=0;i<n;i++)d[i]=c;return d;}
wchar_t *wmemchr(const wchar_t *s,wchar_t c,size_t n){for(size_t i=0;i<n;i++)if(s[i]==c)return (wchar_t *)(s+i);return NULL;}
int wmemcmp(const wchar_t *a,const wchar_t *b,size_t n){for(size_t i=0;i<n;i++)if(a[i]!=b[i])return (a[i]>b[i])-(a[i]<b[i]);return 0;}
#define CLASS(x) int isw##x(wint_t c){return c<128?is##x((int)c):0;}
CLASS(alnum) CLASS(alpha) CLASS(blank) CLASS(cntrl) CLASS(digit) CLASS(graph) CLASS(lower) CLASS(print) CLASS(punct) CLASS(space) CLASS(upper) CLASS(xdigit)
wint_t towlower(wint_t c){return c<128?(wint_t)tolower((int)c):c;}
wint_t towupper(wint_t c){return c<128?(wint_t)toupper((int)c):c;}
static const char *const classes[]={"alnum","alpha","blank","cntrl","digit","graph","lower","print","punct","space","upper","xdigit"};
wctype_t wctype(const char *s){for(unsigned i=0;i<12;i++)if(!strcmp(s,classes[i]))return i+1;return 0;}
int iswctype(wint_t c,wctype_t t){switch(t){case 1:return iswalnum(c);case 2:return iswalpha(c);case 3:return iswblank(c);case 4:return iswcntrl(c);case 5:return iswdigit(c);case 6:return iswgraph(c);case 7:return iswlower(c);case 8:return iswprint(c);case 9:return iswpunct(c);case 10:return iswspace(c);case 11:return iswupper(c);case 12:return iswxdigit(c);default:return 0;}}
wctrans_t wctrans(const char *s){return !strcmp(s,"tolower")?1:!strcmp(s,"toupper")?2:0;}
wint_t towctrans(wint_t c,wctrans_t t){return t==1?towlower(c):t==2?towupper(c):c;}
size_t wcsspn(const wchar_t *s,const wchar_t *accept){size_t n=0;while(s[n]&&wcschr(accept,s[n]))n++;return n;}
size_t wcscspn(const wchar_t *s,const wchar_t *reject){size_t n=0;while(s[n]&&!wcschr(reject,s[n]))n++;return n;}
wchar_t *wcspbrk(const wchar_t *s,const wchar_t *accept){s+=wcscspn(s,accept);return *s?(wchar_t *)s:NULL;}
wchar_t *wcstok(wchar_t *restrict s,const wchar_t *restrict delim,wchar_t **restrict save){if(!s)s=*save;if(!s)return NULL;s+=wcsspn(s,delim);if(!*s){*save=NULL;return NULL;}wchar_t *end=s+wcscspn(s,delim);if(*end){*end=0;*save=end+1;}else *save=NULL;return s;}
int wcscoll(const wchar_t *a,const wchar_t *b){return wcscmp(a,b);}
size_t wcsxfrm(wchar_t *restrict d,const wchar_t *restrict s,size_t n){size_t len=wcslen(s);if(n)wmemcpy(d,s,len<n?len+1:n);return len;}
int mblen(const char *s,size_t n){static mbstate_t st;if(!s){reset(&st);return 0;}size_t r=decode(NULL,s,n,&st);if(r==(size_t)-2||r==(size_t)-1){reset(&st);return -1;}return (int)r;}
int mbtowc(wchar_t *restrict w,const char *restrict s,size_t n){static mbstate_t st;if(!s){reset(&st);return 0;}size_t r=mbrtowc(w,s,n,&st);if(r==(size_t)-2||r==(size_t)-1){reset(&st);return -1;}return (int)r;}
int wctomb(char *s,wchar_t w){static mbstate_t st;if(!s){reset(&st);return 0;}size_t r=encode(s,(uint32_t)w,&st);return r==(size_t)-1?-1:(int)r;}
size_t mbstowcs(wchar_t *restrict d,const char *restrict s,size_t n){mbstate_t st={0};const char *p=s;return mbsrtowcs(d,&p,n,&st);}
size_t wcstombs(char *restrict d,const wchar_t *restrict s,size_t n){mbstate_t st={0};const wchar_t *p=s;return wcsrtombs(d,&p,n,&st);}
