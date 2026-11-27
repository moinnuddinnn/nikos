#include <fenv.h>
#define ROUND_MASK (3u<<22)
#define TRAP_MASK ((31u<<8)|(1u<<15))
#if defined(__aarch64__)
static uint64_t cr(void){uint64_t x; __asm__ volatile("mrs %0, fpcr":"=r"(x)::"memory");return x;}
static uint64_t sr(void){uint64_t x; __asm__ volatile("mrs %0, fpsr":"=r"(x)::"memory");return x;}
static void wc(uint64_t x){__asm__ volatile("msr fpcr, %0\n\tisb"::"r"(x):"memory");}
static void ws(uint64_t x){__asm__ volatile("msr fpsr, %0"::"r"(x):"memory");}
#elif defined(MOS_FENV_MODEL)
static uint64_t c,s;
static uint64_t cr(void){return c;} static uint64_t sr(void){return s;}
static void wc(uint64_t x){c=x;} static void ws(uint64_t x){s=x;}
#else
#error fenv requires AArch64 or explicit test model
#endif
int feclearexcept(int e){ws(sr()&~(uint64_t)(e&FE_ALL_EXCEPT));return 0;}
int fegetexceptflag(fexcept_t *f,int e){*f=(fexcept_t)(sr()&e&FE_ALL_EXCEPT);return 0;}
int feraiseexcept(int e){ws(sr()|(e&FE_ALL_EXCEPT));return 0;}
int fesetexceptflag(const fexcept_t *f,int e){unsigned m=e&FE_ALL_EXCEPT;ws((sr()&~(uint64_t)m)|(*f&m));return 0;}
int fetestexcept(int e){return (int)(sr()&e&FE_ALL_EXCEPT);}
int fegetround(void){return (int)(cr()&ROUND_MASK);}
int fesetround(int r){if(r!=FE_TONEAREST&&r!=FE_UPWARD&&r!=FE_DOWNWARD&&r!=FE_TOWARDZERO)return -1;wc((cr()&~(uint64_t)ROUND_MASK)|(unsigned)r);return 0;}
int fegetenv(fenv_t *e){e->fpcr=cr();e->fpsr=sr();return 0;}
int feholdexcept(fenv_t *e){fegetenv(e);wc(cr()&~(uint64_t)TRAP_MASK);feclearexcept(FE_ALL_EXCEPT);return 0;}
int fesetenv(const fenv_t *e){if(e==FE_DFL_ENV){wc(0);ws(0);}else{wc(e->fpcr&~(uint64_t)TRAP_MASK);ws(e->fpsr);}return 0;}
int feupdateenv(const fenv_t *e){int flags=fetestexcept(FE_ALL_EXCEPT);fesetenv(e);return feraiseexcept(flags);}
