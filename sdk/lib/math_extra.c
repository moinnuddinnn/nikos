/* Binary64 bootstrap extensions. No claim of complete Annex F conformance. */
#include <math.h>
#include <stdint.h>
#include <errno.h>
#ifndef MOS_SDK_PICO_MATH
typedef union {double d;uint64_t u;} bits;
double fmin(double x,double y){if(isnan(x))return y;if(isnan(y))return x;if(x==y)return signbit(x)?x:y;return x<y?x:y;}
double fmax(double x,double y){if(isnan(x))return y;if(isnan(y))return x;if(x==y)return signbit(x)?y:x;return x>y?x:y;}
double fdim(double x,double y){if(isnan(x)||isnan(y))return x+y;return x>y?x-y:0.;}
double modf(double x,double *whole){*whole=trunc(x);if(isnan(x))return x;if(isinf(x)||x==*whole)return copysign(0.,x);return x-*whole;}
double frexp(double x,int *e){bits b={.d=x};unsigned ex=(unsigned)((b.u>>52)&2047);*e=0;if(!ex){if(x==0)return x;b.d=x*0x1p54;ex=(unsigned)((b.u>>52)&2047);*e=-54;}if(ex==2047)return x;*e+=(int)ex-1022;b.u=(b.u&UINT64_C(0x800fffffffffffff))|(UINT64_C(1022)<<52);return b.d;}
double scalbn(double x,int n){
 if(x==0||!isfinite(x))return x;
 if(n>1023){x*=0x1p1023;n-=1023;if(n>1023){x*=0x1p1023;n-=1023;if(n>1023)n=1023;}}
 if(n< -1022){x*=0x1p-969;n+=969;if(n< -1022){x*=0x1p-969;n+=969;if(n< -1022)n=-1022;}}
 bits b={.u=(uint64_t)(1023+n)<<52};double r=x*b.d;if(isinf(r)||r==0)errno=ERANGE;return r;
}
double ldexp(double x,int n){return scalbn(x,n);}
double nextafter(double x,double y){if(isnan(x)||isnan(y))return x+y;if(x==y)return y;bits b={.d=x};if(x==0){b.u=1|((uint64_t)!!signbit(y)<<63);}else if((x<y)==(x>0))b.u++;else b.u--;if(isinf(b.d)||fabs(b.d)<0x1p-1022)errno=ERANGE;return b.d;}
/* Repeated exponent-aligned subtraction; at most binary64 exponent range steps. */
double fmod(double x,double y){if(isnan(x)||isnan(y))return x+y;if(!y||isinf(x)){errno=EDOM;return NAN;}if(isinf(y))return x;double a=fabs(x),b=fabs(y);if(a<b)return x;int ae,be;double bm=frexp(b,&be);while(a>=b){double am=frexp(a,&ae);int n=ae-be-(bm>am);double d=scalbn(b,n);a-=d;}return copysign(a,x);}
#endif
