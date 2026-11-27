#ifndef MOS_FENV_H
#define MOS_FENV_H
#include <stdint.h>
typedef uint32_t fexcept_t;
typedef struct { uint64_t fpcr, fpsr; } fenv_t;
#define FE_INVALID 1
#define FE_DIVBYZERO 2
#define FE_OVERFLOW 4
#define FE_UNDERFLOW 8
#define FE_INEXACT 16
#define FE_ALL_EXCEPT 31
#define FE_TONEAREST 0
#define FE_UPWARD (1 << 22)
#define FE_DOWNWARD (2 << 22)
#define FE_TOWARDZERO (3 << 22)
#define FE_DFL_ENV ((const fenv_t *)-1)
int feclearexcept(int); int fegetexceptflag(fexcept_t *,int);
int feraiseexcept(int); int fesetexceptflag(const fexcept_t *,int); int fetestexcept(int);
int fegetround(void); int fesetround(int);
int fegetenv(fenv_t *); int feholdexcept(fenv_t *); int fesetenv(const fenv_t *); int feupdateenv(const fenv_t *);
#endif
