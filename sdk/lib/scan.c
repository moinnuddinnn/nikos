/* Bounded bootstrap formatted input: integers, strings, characters, %n, %%.
 * Not full ISO scanf: no floating-point, scansets, or multibyte conversions. */
#include <stdio.h>
#include <stdint.h>
#include <limits.h>
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdbool.h>
typedef struct {const unsigned char *s; FILE *f; unsigned count;} source;
static int take(source *s){int c=s->f?fgetc(s->f):*s->s?*s->s++:EOF;if(c!=EOF)s->count++;return c;}
static void back(source *s,int c){if(c==EOF)return;if(s->f)ungetc(c,s->f);else s->s--;s->count--;}
static int nonspace(source *s){int c;do{c=take(s);}while(c!=EOF&&isspace(c));return c;}
static int digitval(int c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return 99;}
#define STORE_SIGNED(v) do{switch(len){case 1:*va_arg(ap,signed char*)=(signed char)(v);break;case 2:*va_arg(ap,short*)=(short)(v);break;case 3:*va_arg(ap,long*)=(long)(v);break;case 4:*va_arg(ap,long long*)=(long long)(v);break;case 5:*va_arg(ap,ptrdiff_t*)=(ptrdiff_t)(v);break;case 6:*va_arg(ap,intmax_t*)=(intmax_t)(v);break;default:*va_arg(ap,int*)=(int)(v);}}while(0)
#define STORE_UNSIGNED(v) do{switch(len){case 1:*va_arg(ap,unsigned char*)=(unsigned char)(v);break;case 2:*va_arg(ap,unsigned short*)=(unsigned short)(v);break;case 3:*va_arg(ap,unsigned long*)=(unsigned long)(v);break;case 4:*va_arg(ap,unsigned long long*)=(unsigned long long)(v);break;case 5:*va_arg(ap,size_t*)=(size_t)(v);break;case 6:*va_arg(ap,uintmax_t*)=(uintmax_t)(v);break;default:*va_arg(ap,unsigned*)=(unsigned)(v);}}while(0)
static int scan(source *s,const char *fmt,va_list ap){
 int assigned=0,completed=0;
 while(*fmt){
  if(isspace((unsigned char)*fmt)){while(isspace((unsigned char)*fmt))fmt++;int c=nonspace(s);back(s,c);continue;}
  if(*fmt!='%'){int c=take(s);if(c==EOF)return completed?assigned:EOF;if(c!=(unsigned char)*fmt){back(s,c);return assigned;}fmt++;continue;}
  fmt++;if(*fmt=='%'){int c=take(s);if(c==EOF)return completed?assigned:EOF;if(c!='%'){back(s,c);return assigned;}fmt++;continue;}
  int skip=*fmt=='*';if(skip)fmt++;unsigned width=0;bool specified=false;
  while(isdigit((unsigned char)*fmt)){specified=true;if(width>100000u){errno=EINVAL;return assigned;}width=width*10u+(unsigned)(*fmt++-'0');}
  if(specified&&!width){errno=EINVAL;return assigned;}
  int len=0;if(*fmt=='h'){fmt++;len=2;if(*fmt=='h'){fmt++;len=1;}}else if(*fmt=='l'){fmt++;len=3;if(*fmt=='l'){fmt++;len=4;}}else if(*fmt=='z'){fmt++;len=5;}else if(*fmt=='j'){fmt++;len=6;}
  char op=*fmt;if(!op){errno=EINVAL;return assigned;}fmt++;
  if(op=='n'){if(skip||specified){errno=EINVAL;return assigned;}STORE_SIGNED(s->count);completed++;continue;}
  if(op=='c'||op=='s'){
   if(len){errno=EINVAL;return assigned;}
   if(!specified)width=op=='c'?1:UINT_MAX;
   int c=op=='s'?nonspace(s):take(s);if(c==EOF)return completed?assigned:EOF;
   char *p=skip?NULL:va_arg(ap,char*);unsigned n=0;
   for(;;){if(c==EOF|| (op=='s'&&isspace(c))){back(s,c);break;}if(p)p[n]=(char)c;n++;if(n==width)break;c=take(s);}
   if(op=='c'&&n!=width)return completed?assigned:EOF;
   if(!n)return assigned;
   if(p){if(op=='s')p[n]=0;assigned++;}completed++;continue;
  }
  if(op!='d'&&op!='i'&&op!='u'&&op!='o'&&op!='x'&&op!='X'){errno=EINVAL;return assigned;}
  if(!specified)width=UINT_MAX;
  int c=nonspace(s);if(c==EOF)return completed?assigned:EOF;
  bool neg=c=='-';if(c=='+'||c=='-'){if(!--width)return assigned;c=take(s);}
  unsigned base=op=='o'?8u:(op=='x'||op=='X')?16u:op=='i'?0u:10u;
  uint64_t v=0;unsigned n=0;bool over=false;
  if(c=='0'&&(!base||base==16)){n=1;if(!base)base=8;if(--width){c=take(s);if((c=='x'||c=='X')&&(op=='i'||op=='x'||op=='X')){base=16;n=0;if(--width)c=take(s);else c=EOF;}}else c=EOF;}
  if(!base)base=10;
  while(width&&c!=EOF){int d=digitval(c);if((unsigned)d>=base)break;if(v>(UINT64_MAX-(unsigned)d)/base)over=true;else if(!over)v=v*base+(unsigned)d;n++;if(!--width){c=EOF;break;}c=take(s);}
  back(s,c);if(!n)return assigned;
  if(over){errno=ERANGE;return assigned;}
  if(!skip){if(op=='d'||op=='i'){uint64_t limit=len==1?SCHAR_MAX:len==2?SHRT_MAX:len==3?LONG_MAX:len==4?LLONG_MAX:len==5?PTRDIFF_MAX:len==6?INTMAX_MAX:INT_MAX;if(v>limit+(unsigned)neg){errno=ERANGE;return assigned;}int64_t z=neg?(v==(UINT64_C(1)<<63)?INT64_MIN:-(int64_t)v):(int64_t)v;STORE_SIGNED(z);}else{uint64_t limit=len==1?UCHAR_MAX:len==2?USHRT_MAX:len==3?ULONG_MAX:len==4?ULLONG_MAX:len==5?SIZE_MAX:len==6?UINTMAX_MAX:UINT_MAX;if(v>limit){errno=ERANGE;return assigned;}if(neg)v=0-v;STORE_UNSIGNED(v);}assigned++;}completed++;
 }
 return assigned;
}
int vsscanf(const char *restrict p,const char *restrict f,va_list ap){source s={.s=(const unsigned char*)p};return scan(&s,f,ap);}
int sscanf(const char *restrict p,const char *restrict f,...){va_list ap;va_start(ap,f);int n=vsscanf(p,f,ap);va_end(ap);return n;}
int vfscanf(FILE *restrict p,const char *restrict f,va_list ap){source s={.f=p};return scan(&s,f,ap);}
int fscanf(FILE *restrict p,const char *restrict f,...){va_list ap;va_start(ap,f);int n=vfscanf(p,f,ap);va_end(ap);return n;}
int vscanf(const char *restrict f,va_list ap){return vfscanf(stdin,f,ap);}
int scanf(const char *restrict f,...){va_list ap;va_start(ap,f);int n=vscanf(f,ap);va_end(ap);return n;}
