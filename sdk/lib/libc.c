/* MicroLibC bootstrap: single trusted invocation, ASCII C locale, integer IO.
 * No writable ELF globals: per-run context in reserved x28. */
#include <stdint.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdarg.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <microos.h>
#include "sdk_abi.h"
#ifdef MOS_SDK_HOST_TEST
static unsigned char *test_ctx;
void mos_sdk_test_context(void *p){test_ctx=p;}
static unsigned char *ctx(void){return test_ctx;}
#else
static unsigned char *ctx(void){unsigned char *p;__asm__ volatile("mov %0, x28":"=r"(p));return p;}
#endif
static mos_sdk_io_t *io(void){return (mos_sdk_io_t*)ctx();}
mos_fs_call_t mos_sdk_fs_callback(void){return io()->fs_call;}
uint32_t mos_sdk_stdin_handle(void){return io()->stdin_handle;}
int64_t mos_sdk_wall_time(void){return io()->wall_time?io()->wall_time():-1;}
int *mos_errno_location(void){return &io()->error;}
uint32_t mos_argument(void){return io()->reserved;}
/* Header and payload are 16-byte aligned. size excludes header. */
typedef struct { size_t size; uint64_t used; } block_t;
_Static_assert(sizeof(block_t)==16,"SDK heap header");
static block_t *first(void){return (block_t*)(ctx()+MOS_SDK_HEAP_OFFSET);}
static unsigned char *end(void){return ctx()+MOS_SDK_BYTES;}
static block_t *next(block_t *b){return (block_t*)((unsigned char*)(b+1)+b->size);}
void mos_sdk_start(uint32_t arg){io()->length=0;io()->flags=0;io()->error=0;io()->reserved=arg;first()->size=MOS_SDK_BYTES-MOS_SDK_HEAP_OFFSET-sizeof(block_t);first()->used=0;}
void *malloc(size_t n){
 if(!n)return NULL;
 if(n>MOS_SDK_BYTES-16){errno=ENOMEM;return NULL;} n=(n+15)&~(size_t)15;
 for(block_t *b=first();(unsigned char*)b<end();b=next(b))if(!b->used&&b->size>=n){
  if(b->size-n>=32){size_t old=b->size;b->size=n;block_t *q=next(b);q->size=old-n-16;q->used=0;}b->used=1;return b+1;
 }errno=ENOMEM;return NULL;
}
static block_t *find(void *p){for(block_t *b=first();(unsigned char*)b<end();b=next(b))if((void*)(b+1)==p&&b->used)return b;return NULL;}
void free(void *p){if(!p)return;block_t *b=find(p);if(!b)return;b->used=0;
 for(b=first();(unsigned char*)b<end();){block_t *q=next(b);if(!b->used&&(unsigned char*)q<end()&&!q->used)b->size+=16+q->size;else b=q;}}
void *calloc(size_t n,size_t s){if(s&&n>SIZE_MAX/s){errno=ENOMEM;return NULL;}size_t k=n*s;void *p=malloc(k);if(p)memset(p,0,k);return p;}
void *realloc(void *p,size_t n){if(!p)return malloc(n);if(!n){free(p);return NULL;}block_t *b=find(p);if(!b)return NULL;if(n<=b->size)return p;void *q=malloc(n);if(q){memcpy(q,p,b->size);free(p);}return q;}
size_t strlen(const char *s){const char *p=s;while(*p)++p;return (size_t)(p-s);}
int strcmp(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return (unsigned char)*a-(unsigned char)*b;}
int strncmp(const char *a,const char *b,size_t n){while(n&&*a&&*a==*b){a++;b++;n--;}return n?(unsigned char)*a-(unsigned char)*b:0;}
char *strcpy(char *restrict d,const char *restrict s){char *p=d;while((*p++=*s++)) {}return d;}
char *strncpy(char *restrict d,const char *restrict s,size_t n){size_t i=0;for(;i<n&&s[i];i++)d[i]=s[i];for(;i<n;i++)d[i]=0;return d;}
char *strcat(char *restrict d,const char *restrict s){strcpy(d+strlen(d),s);return d;}
char *strncat(char *restrict d,const char *restrict s,size_t n){char *p=d+strlen(d);while(n--&&*s)*p++=*s++;*p=0;return d;}
void *memchr(const void *p,int c,size_t n){const unsigned char *s=p;while(n--){if(*s==(unsigned char)c)return (void*)s;s++;}return NULL;}
char *strchr(const char *s,int c){for(;;s++){if((unsigned char)*s==(unsigned char)c)return (char*)s;if(!*s)return NULL;}}
char *strrchr(const char *s,int c){const char *r=NULL;do{if((unsigned char)*s==(unsigned char)c)r=s;}while(*s++);return (char*)r;}
char *strstr(const char *s,const char *q){size_t n=strlen(q);if(!n)return (char*)s;for(;*s;s++)if(!strncmp(s,q,n))return (char*)s;return NULL;}
int isupper(int c){return c>='A'&&c<='Z';}int islower(int c){return c>='a'&&c<='z';}int isalpha(int c){return isupper(c)||islower(c);}int isdigit(int c){return c>='0'&&c<='9';}int isalnum(int c){return isalpha(c)||isdigit(c);}int isblank(int c){return c==' '||c=='\t';}int isspace(int c){return c==' '||(c>=9&&c<=13);}int iscntrl(int c){return (c>=0&&c<32)||c==127;}int isprint(int c){return c>=32&&c<127;}int isgraph(int c){return c>32&&c<127;}int ispunct(int c){return isgraph(c)&&!isalnum(c);}int isxdigit(int c){return isdigit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F');}int tolower(int c){return isupper(c)?c+32:c;}int toupper(int c){return islower(c)?c-32:c;}
int abs(int x){return x<0?-x:x;}long labs(long x){return x<0?-x:x;}
static int digit(int c){if(isdigit(c))return c-'0';c=tolower(c);return c>='a'&&c<='z'?c-'a'+10:99;}
static unsigned long parse(const char *s,char **e,int base,unsigned long poslim,unsigned long neglim,int *neg,int *over){const char *p=s;while(isspace((unsigned char)*p))p++;*neg=*p=='-';if(*p=='-'||*p=='+')p++;*over=0;if(base!=0&&(base<2||base>36)){errno=EINVAL;if(e)*e=(char*)s;return 0;}if((base==0||base==16)&&p[0]=='0'&&(p[1]=='x'||p[1]=='X')&&digit((unsigned char)p[2])<16){p+=2;base=16;}if(!base)base=*p=='0'?8:10;const char *start=p;unsigned long lim=*neg?neglim:poslim,v=0;int d;while((d=digit((unsigned char)*p))<base){if(v>(lim-(unsigned)d)/(unsigned)base)*over=1;else if(!*over)v=v*(unsigned)base+(unsigned)d;p++;}if(e)*e=(char*)(p==start?s:p);if(*over){errno=ERANGE;return lim;}return v;}
long strtol(const char *restrict s,char **restrict e,int b){int neg,over;unsigned long v=parse(s,e,b,LONG_MAX,(unsigned long)LONG_MAX+1,&neg,&over);if(neg)return v==(unsigned long)LONG_MAX+1?LONG_MIN:-(long)v;return (long)v;}
unsigned long strtoul(const char *restrict s,char **restrict e,int b){int neg,over;unsigned long v=parse(s,e,b,ULONG_MAX,ULONG_MAX,&neg,&over);return neg&&!over?0ul-v:v;}
int atoi(const char *s){return (int)strtol(s,NULL,10);}
/* Integer formatting plus opt-in bounded binary64 fixed-point formatting. */
static int console_char(unsigned char c){mos_sdk_io_t *o=io();if(o->length>=MOS_SDK_OUTPUT){o->flags|=1;return EOF;}o->output[o->length++]=(char)c;return c;}
int putchar(int c){return console_char((unsigned char)c);}int puts(const char *s){while(*s)if(putchar(*s++)==EOF)return EOF;return putchar('\n')==EOF?EOF:0;}
typedef struct{char *buf;size_t cap,n;int console,error;} sink;
static void out(sink *s,char c){if(s->error)return;if(s->n>=INT_MAX){s->error=1;return;}if(s->console){if(console_char((unsigned char)c)==EOF)s->error=1;}else if(s->cap&&s->n<s->cap-1)s->buf[s->n]=c;s->n++;}
static __attribute__((unused)) void number(sink *s,uint64_t v,unsigned base,int upper){char a[24];unsigned n=0;do{unsigned d=v%base;a[n++]=(char)(d<10?'0'+d:(upper?'A':'a')+d-10);v/=base;}while(v);while(n)out(s,a[--n]);}
#ifdef MOS_SDK_FLOAT
#include "float_format.h"
#endif
/* Width/precision for integer and string conversions; bounded fixed binary64. */
static void repeat(sink *s,char c,unsigned n){while(n--&&!s->error)out(s,c);}
static void field(sink *s,const char *p,unsigned n,const char *prefix,unsigned pn,unsigned zeros,unsigned width,int left,int zero){
 unsigned total=n+pn+zeros,pad=width>total?width-total:0;
 if(!left&&!zero)repeat(s,' ',pad);
 for(unsigned i=0;i<pn;i++)out(s,prefix[i]);
 if(!left&&zero)repeat(s,'0',pad);
 repeat(s,'0',zeros);for(unsigned i=0;i<n;i++)out(s,p[i]);if(left)repeat(s,' ',pad);
}
static int decimal_field(const char **f){int n=0;while(isdigit((unsigned char)**f)){if(n>16383)return -1;n=n*10+*(*f)++-'0';}return n<=16383?n:-1;}
static int format(sink *s,const char *f,va_list ap){
 while(*f&&!s->error){
  if(*f!='%'){out(s,*f++);continue;}f++;
  int left=0,plus=0,space=0,alt=0,zero=0;
  for(;;){if(*f=='-')left=1;else if(*f=='+')plus=1;else if(*f==' ')space=1;else if(*f=='#')alt=1;else if(*f=='0')zero=1;else break;f++;}
  int width=0,precision=-1;
  if(*f=='*'){f++;width=va_arg(ap,int);if(width<0){left=1;if(width < -16383){s->error=1;break;}width=-width;}}
  else width=decimal_field(&f);
  if(width<0||width>16383){s->error=1;break;}
  if(*f=='.'){f++;if(*f=='*'){f++;precision=va_arg(ap,int);if(precision<0)precision=-1;}else{precision=decimal_field(&f);if(precision<0){s->error=1;break;}}if(precision>16383){s->error=1;break;}}
  int len=0;if(*f=='l'){len=1;f++;if(*f=='l'){len=2;f++;}}else if(*f=='z'){len=3;f++;}else if(*f=='h'){len=4;f++;if(*f=='h'){len=5;f++;}}else if(*f=='j'){len=6;f++;}else if(*f=='t'){len=7;f++;}
  char c=*f;if(!c){s->error=1;break;}f++;
  char buf[64],prefix[3];unsigned n=0,pn=0,z=0;
#ifdef MOS_SDK_FLOAT
  if((c=='f'||c=='F')&&len<=1){
   if(precision>12){s->error=1;break;}
   sink tmp={.buf=buf,.cap=sizeof buf};fixed_double(&tmp,va_arg(ap,double),precision<0?6u:(unsigned)precision,c=='F');
   if(tmp.error||tmp.n>=sizeof buf){s->error=1;break;}
   n=(unsigned)tmp.n;const char *p=buf;
   if(n&&*p=='-'){prefix[pn++]='-';p++;n--;}
   else if(plus||space)prefix[pn++]=plus?'+':' ';
   int finite=n&&isdigit((unsigned char)*p);
   if(alt&&precision==0&&finite)buf[tmp.n++]='.',n++;
   field(s,p,n,prefix,pn,0,(unsigned)width,left,zero&&finite&&!left);continue;
  }
#endif
  if(c=='d'||c=='i'||c=='u'||c=='x'||c=='X'||c=='o'||c=='p'){
   uint64_t v;int negative=0;unsigned base=c=='o'?8:c=='x'||c=='X'||c=='p'?16:10;
   if(c=='d'||c=='i'){
    int64_t a=len==2?va_arg(ap,long long):len==1?va_arg(ap,long):len==3||len==7?va_arg(ap,ptrdiff_t):len==6?va_arg(ap,intmax_t):va_arg(ap,int);
    if(len==4)a=(short)a;
    if(len==5)a=(signed char)a;
    negative=a<0;v=negative?(uint64_t)(-(a+1))+1:(uint64_t)a;
    if(negative||plus||space)prefix[pn++]=negative?'-':plus?'+':' ';
   }else if(c=='p'){if(len){s->error=1;break;}v=(uintptr_t)va_arg(ap,void*);prefix[pn++]='0';prefix[pn++]='x';}
   else{
    if(len==4)v=(unsigned short)va_arg(ap,int);else if(len==5)v=(unsigned char)va_arg(ap,int);else v=len==2?va_arg(ap,unsigned long long):len==1?va_arg(ap,unsigned long):len==3||len==7?va_arg(ap,size_t):len==6?va_arg(ap,uintmax_t):va_arg(ap,unsigned);
    if(alt&&v&&base==16){prefix[pn++]='0';prefix[pn++]=c=='X'?'X':'x';}
   }
   if(v||precision!=0||c=='p'){do{unsigned d=v%base;buf[n++]=(char)(d<10?'0'+d:(c=='X'?'A':'a')+d-10);v/=base;}while(v);}
   for(unsigned i=0;i<n/2;i++){char t=buf[i];buf[i]=buf[n-1-i];buf[n-1-i]=t;}
   if(precision>(int)n)z=(unsigned)precision-n;
   if(alt&&base==8&&!z&&(!n||buf[0]!='0'))z=1;
   field(s,buf,n,prefix,pn,z,(unsigned)width,left,zero&&!left&&precision<0);continue;
  }
  if(c=='s'&&!len){const char *p=va_arg(ap,const char*);if(!p)p="(null)";while((precision<0||n<(unsigned)precision)&&p[n])n++;field(s,p,n,prefix,0,0,(unsigned)width,left,0);}
  else if(c=='c'&&!len){buf[0]=(char)va_arg(ap,int);field(s,buf,1,prefix,0,0,(unsigned)width,left,0);}
  else if(c=='%'&&!len)out(s,'%');
  else if(c=='n'){
   if(len==1)*va_arg(ap,long*)=(long)s->n;else if(len==2)*va_arg(ap,long long*)=(long long)s->n;else if(len==3||len==7)*va_arg(ap,ptrdiff_t*)=(ptrdiff_t)s->n;else if(len==4)*va_arg(ap,short*)=(short)s->n;else if(len==5)*va_arg(ap,signed char*)=(signed char)s->n;else if(len==6)*va_arg(ap,intmax_t*)=(intmax_t)s->n;else *va_arg(ap,int*)=(int)s->n;
  }else s->error=1;
 }
 if(!s->console&&s->cap)s->buf[s->n<s->cap?s->n:s->cap-1]=0;
 return s->error?-1:(int)s->n;
}
int vprintf(const char *f,va_list ap){sink s={.console=1};return format(&s,f,ap);}int printf(const char *f,...){va_list ap;va_start(ap,f);int n=vprintf(f,ap);va_end(ap);return n;}
int vsnprintf(char *b,size_t n,const char *f,va_list ap){sink s={.buf=b,.cap=n};return format(&s,f,ap);}int snprintf(char *b,size_t n,const char *f,...){va_list ap;va_start(ap,f);int r=vsnprintf(b,n,f,ap);va_end(ap);return r;}

/* Sorting and searching: insertion sort, no allocations or comparator globals. */
void qsort(void *base,size_t n,size_t size,int (*cmp)(const void*,const void*)){
 if(!size || n<2 || n>SIZE_MAX/size)return;
 unsigned char *p=base;
 for(size_t i=1;i<n;i++)for(size_t j=i;j && cmp(p+(j-1)*size,p+j*size)>0;j--){
  for(size_t k=0;k<size;k++){unsigned char t=p[(j-1)*size+k];p[(j-1)*size+k]=p[j*size+k];p[j*size+k]=t;}
 }
}
void *bsearch(const void *key,const void *base,size_t n,size_t size,int (*cmp)(const void*,const void*)){
 if(!size || n>SIZE_MAX/size)return NULL;
 const unsigned char *p=base;size_t lo=0,hi=n;
 while(lo<hi){size_t mid=lo+(hi-lo)/2;const void *v=p+mid*size;int c=cmp(key,v);if(c<0)hi=mid;else if(c>0)lo=mid+1;else return (void*)v;}
 return NULL;
}
size_t strspn(const char *s,const char *accept){size_t n=0;while(s[n]&&strchr(accept,s[n]))n++;return n;}
size_t strcspn(const char *s,const char *reject){size_t n=0;while(s[n]&&!strchr(reject,s[n]))n++;return n;}
char *strpbrk(const char *s,const char *accept){s+=strcspn(s,accept);return *s?(char*)s:NULL;}
int strcoll(const char *a,const char *b){return strcmp(a,b);}
size_t strxfrm(char *restrict d,const char *restrict s,size_t n){size_t k=strlen(s);if(n){size_t copy=k<n?k+1:n;memcpy(d,s,copy);}return k;}

int vsprintf(char *restrict b,const char *restrict f,va_list ap){return vsnprintf(b,SIZE_MAX,f,ap);}
int sprintf(char *restrict b,const char *restrict f,...){va_list ap;va_start(ap,f);int n=vsprintf(b,f,ap);va_end(ap);return n;}
long long llabs(long long x){return x<0?-x:x;}
div_t div(int a,int b){return (div_t){a/b,a%b};}
ldiv_t ldiv(long a,long b){return (ldiv_t){a/b,a%b};}
lldiv_t lldiv(long long a,long long b){return (lldiv_t){a/b,a%b};}
/* Both long and long long are 64-bit on the supported LP64 targets. */
_Static_assert(LONG_MAX==LLONG_MAX && ULONG_MAX==ULLONG_MAX,"MicroLibC requires LP64");
long long strtoll(const char *restrict s,char **restrict e,int b){return strtol(s,e,b);}
unsigned long long strtoull(const char *restrict s,char **restrict e,int b){return strtoul(s,e,b);}
long atol(const char *s){return strtol(s,NULL,10);}
long long atoll(const char *s){return strtoll(s,NULL,10);}

intmax_t imaxabs(intmax_t v){return v<0?-v:v;}
imaxdiv_t imaxdiv(intmax_t a,intmax_t b){return (imaxdiv_t){a/b,a%b};}
intmax_t strtoimax(const char *restrict s,char **restrict e,int b){return strtol(s,e,b);}
uintmax_t strtoumax(const char *restrict s,char **restrict e,int b){return strtoul(s,e,b);}
static int wide_digit(wchar_t c){return c>=L'0'&&c<=L'9'?c-L'0':c>=L'a'&&c<=L'z'?c-L'a'+10:c>=L'A'&&c<=L'Z'?c-L'A'+10:99;}
static uintmax_t wide_parse(const wchar_t *s,wchar_t **end,int base,uintmax_t poslim,uintmax_t neglim,int *neg,int *over){
 const wchar_t *p=s;while(*p==L' '||(*p>=9&&*p<=13))p++;
 *neg=*p==L'-';*over=0;if(*p==L'-'||*p==L'+')p++;
 if(base!=0&&(base<2||base>36)){errno=EINVAL;if(end)*end=(wchar_t*)s;return 0;}
 if((base==0||base==16)&&p[0]==L'0'&&(p[1]==L'x'||p[1]==L'X')&&wide_digit(p[2])<16){p+=2;base=16;}
 if(!base)base=*p==L'0'?8:10;
 const wchar_t *start=p;uintmax_t limit=*neg?neglim:poslim,v=0;int d;
 while((d=wide_digit(*p))<base){if(v>(limit-(unsigned)d)/(unsigned)base)*over=1;else if(!*over)v=v*(unsigned)base+(unsigned)d;p++;}
 if(end)*end=(wchar_t*)(p==start?s:p);
 if(*over){errno=ERANGE;return limit;}return v;
}
intmax_t wcstoimax(const wchar_t *restrict s,wchar_t **restrict e,int b){int neg,over;uintmax_t v=wide_parse(s,e,b,INTMAX_MAX,(uintmax_t)INTMAX_MAX+1,&neg,&over);return neg?(v==(uintmax_t)INTMAX_MAX+1?INTMAX_MIN:-(intmax_t)v):(intmax_t)v;}
uintmax_t wcstoumax(const wchar_t *restrict s,wchar_t **restrict e,int b){int neg,over;uintmax_t v=wide_parse(s,e,b,UINTMAX_MAX,UINTMAX_MAX,&neg,&over);return neg&&!over?0-v:v;}
