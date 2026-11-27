/* ABI v2 only: termination unwinds to the existing runner, not a kernel fault. */
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include <setjmp.h>
#include <errno.h>
#include <locale.h>
#include <limits.h>
#include <string.h>
static jmp_buf termination;
static int status,active;
static void (*normal[32])(void),(*quick[32])(void);
static unsigned nn,nq;
static mos_sighandler_t handlers[16];
int main(void);
int mos_sdk_main(void){
 active=1;
 if(setjmp(termination)==0)exit(main());
 active=0;return status;
}
int atexit(void (*f)(void)){if(nn==32)return -1;normal[nn++]=f;return 0;}
int at_quick_exit(void (*f)(void)){if(nq==32)return -1;quick[nq++]=f;return 0;}
_Noreturn void _Exit(int s){status=s;if(active)longjmp(termination,1);__builtin_trap();}
_Noreturn void exit(int s){while(nn)normal[--nn]();_Exit(s);}
_Noreturn void quick_exit(int s){while(nq)quick[--nq]();_Exit(s);}
static int valid(int s){return s==SIGABRT||s==SIGFPE||s==SIGILL||s==SIGINT||s==SIGSEGV||s==SIGTERM;}
mos_sighandler_t signal(int s,mos_sighandler_t f){if(!valid(s)||f==SIG_ERR){errno=EINVAL;return SIG_ERR;}mos_sighandler_t old=handlers[s];handlers[s]=f;return old;}
int raise(int s){if(!valid(s)){errno=EINVAL;return -1;}mos_sighandler_t f=handlers[s];if(f==SIG_IGN)return 0;if(f==SIG_DFL)_Exit(EXIT_FAILURE);handlers[s]=SIG_DFL;f(s);return 0;}
_Noreturn void abort(void){(void)raise(SIGABRT);_Exit(EXIT_FAILURE);}
_Noreturn void mos_assert_fail(const char *e,const char *file,int line,const char *fn){printf("Assertion failed: %s (%s:%d, %s)\n",e,file,line,fn);abort();}
char *getenv(const char *s){(void)s;return NULL;}
int system(const char *s){if(!s)return 0;errno=EINVAL;return -1;}
static char empty[]="",dot[]=".",c_locale[]="C",utf_locale[]="C.UTF-8";
static unsigned locale_mask;
static char mixed_locale[]="MOS-C-MIX:00";
int mos_utf8_locale(void){return (locale_mask & (1u<<LC_CTYPE))!=0;}
size_t mos_mb_cur_max(void){return mos_utf8_locale()?4:1;}
char *setlocale(int category,const char *s){
 if(category<LC_ALL||category>LC_TIME)return NULL;
 unsigned mask=category==LC_ALL?62u:1u<<category;
 if(s){
  if(!*s||!strcmp(s,"C"))locale_mask &= ~mask;
  else if(!strcmp(s,"C.UTF-8"))locale_mask |= mask;
  else if(category==LC_ALL && strlen(s)==12 && !strncmp(s,"MOS-C-MIX:",10) && s[10]>='0'&&s[10]<='3'&&s[11]>='0'&&s[11]<='9'){
   unsigned v=(unsigned)(s[10]-'0')*10+(unsigned)(s[11]-'0'); if(v>31)return NULL;locale_mask=v<<1;
  } else return NULL;
 }
 unsigned selected=locale_mask&mask;
 if(!selected)return c_locale;
 if(selected==mask)return utf_locale;
 unsigned v=locale_mask>>1;mixed_locale[10]=(char)('0'+v/10);mixed_locale[11]=(char)('0'+v%10);return mixed_locale;
}
struct lconv *localeconv(void){static struct lconv l={.decimal_point=dot,.thousands_sep=empty,.grouping=empty,.int_curr_symbol=empty,.currency_symbol=empty,.mon_decimal_point=empty,.mon_thousands_sep=empty,.mon_grouping=empty,.positive_sign=empty,.negative_sign=empty,.int_frac_digits=CHAR_MAX,.frac_digits=CHAR_MAX,.p_cs_precedes=CHAR_MAX,.p_sep_by_space=CHAR_MAX,.n_cs_precedes=CHAR_MAX,.n_sep_by_space=CHAR_MAX,.p_sign_posn=CHAR_MAX,.n_sign_posn=CHAR_MAX,.int_p_cs_precedes=CHAR_MAX,.int_p_sep_by_space=CHAR_MAX,.int_n_cs_precedes=CHAR_MAX,.int_n_sep_by_space=CHAR_MAX,.int_p_sign_posn=CHAR_MAX,.int_n_sign_posn=CHAR_MAX};return &l;}
static unsigned rng=1;
void srand(unsigned s){rng=s;}
int rand(void){rng=rng*1103515245u+12345u;return (int)(rng&0x7fffffffu);}
static char *tok;
char *strtok(char *restrict s,const char *restrict delim){if(s)tok=s;if(!tok)return NULL;tok+=strspn(tok,delim);if(!*tok){tok=NULL;return NULL;}char *r=tok;tok+=strcspn(tok,delim);if(*tok)*tok++=0;else tok=NULL;return r;}
char *strerror(int e){switch(e){case 0:return "Success";case EINVAL:return "Invalid argument";case EIO:return "I/O error";case ENOENT:return "No such file";case ENOMEM:return "Out of memory";case ERANGE:return "Range error";case EDOM:return "Domain error";case ENOSPC:return "No space left";case EBADF:return "Bad file handle";case EBUSY:return "Resource busy";case EEXIST:return "File exists";case EISDIR:return "Is a directory";case EMFILE:return "Too many open files";case ENAMETOOLONG:return "Name too long";case EILSEQ:return "Invalid byte sequence";default:return "Unknown error";}}
