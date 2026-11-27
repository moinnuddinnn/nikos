/* Small binary64 baseline; not a replacement for upstream libm. */
#include <math.h>
#include <complex.h>
#include <stdint.h>
#include <errno.h>
typedef union { double d; uint64_t u; } bits64;
#ifndef MOS_SDK_PICO_MATH
double fabs(double x){bits64 b={.d=x};b.u&=UINT64_C(0x7fffffffffffffff);return b.d;}
double copysign(double x,double y){bits64 a={.d=x},b={.d=y};a.u=(a.u&UINT64_C(0x7fffffffffffffff))|(b.u&UINT64_C(0x8000000000000000));return a.d;}
double sqrt(double x){double y;if(x<0)errno=EDOM;
#if defined(__aarch64__)
 __asm__ volatile("fsqrt %d0, %d1":"=w"(y):"w"(x));
#elif defined(__x86_64__)
 __asm__ volatile("sqrtsd %1, %0":"=x"(y):"x"(x));
#else
#error Unsupported host for bootstrap sqrt
#endif
 return y;}
double trunc(double x){bits64 b={.d=x};int e=(int)((b.u>>52)&2047)-1023;if(e<0)b.u&=UINT64_C(0x8000000000000000);else if(e<52)b.u&=~((UINT64_C(1)<<(52-e))-1);return b.d;}
double floor(double x){double t=trunc(x);return x<t?t-1:t;}
double ceil(double x){double t=trunc(x);return x>t?t+1:t;}
double round(double x){double a=fabs(x),t=trunc(a);return copysign(a-t>=0.5?t+1:t,x);}
double hypot(double x,double y){x=fabs(x);y=fabs(y);if(isinf(x)||isinf(y))return HUGE_VAL;if(isnan(x)||isnan(y))return x+y;if(x<y){double t=x;x=y;y=t;}if(x==0)return 0;double r=y/x,z=x*sqrt(1+r*r);if(isinf(z))errno=ERANGE;return z;}
#endif
double creal(double complex z){return __real__ z;}
double cimag(double complex z){return __imag__ z;}
double cabs(double complex z){return hypot(creal(z),cimag(z));}
