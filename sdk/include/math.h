#ifndef MOS_SDK_MATH_H
#define MOS_SDK_MATH_H
/* Binary64 bootstrap. Full upstream libm is an opt-in build. */
#define HUGE_VAL (__builtin_huge_val())
#define HUGE_VALF (__builtin_huge_valf())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define isfinite(x) __builtin_isfinite(x)
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define signbit(x) __builtin_signbit(x)
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define fpclassify(x) __builtin_fpclassify(FP_NAN,FP_INFINITE,FP_NORMAL,FP_SUBNORMAL,FP_ZERO,(x))
#define isnormal(x) (fpclassify(x)==FP_NORMAL)
double sqrt(double);
double fabs(double);
double copysign(double,double);
double trunc(double);
double floor(double);
double ceil(double);
double round(double);
double hypot(double,double);
double fmin(double,double); double fmax(double,double); double fdim(double,double);
double modf(double,double *); double frexp(double,int *);
double scalbn(double,int); double ldexp(double,int); double nextafter(double,double); double fmod(double,double);
#define HUGE_VALL (__builtin_huge_vall())
#define MATH_ERRNO 1
#define MATH_ERREXCEPT 2
#ifdef MOS_SDK_PICO_MATH
/* The pinned upstream configuration disables math errno. Individual functions
 * are only available if the linked archive actually supplies them. */
#define MOS_MATH_UNARY(n) float n##f(float); double n(double); long double n##l(long double);
#define MOS_MATH_BINARY(n) float n##f(float,float); double n(double,double); long double n##l(long double,long double);
MOS_MATH_UNARY(acos)
MOS_MATH_UNARY(asin)
MOS_MATH_UNARY(atan)
MOS_MATH_UNARY(cos)
MOS_MATH_UNARY(sin)
MOS_MATH_UNARY(tan)
MOS_MATH_UNARY(acosh)
MOS_MATH_UNARY(asinh)
MOS_MATH_UNARY(atanh)
MOS_MATH_UNARY(cosh)
MOS_MATH_UNARY(sinh)
MOS_MATH_UNARY(tanh)
MOS_MATH_UNARY(exp)
MOS_MATH_UNARY(exp2)
MOS_MATH_UNARY(expm1)
MOS_MATH_UNARY(log)
MOS_MATH_UNARY(log10)
MOS_MATH_UNARY(log1p)
MOS_MATH_UNARY(log2)
MOS_MATH_UNARY(logb)
MOS_MATH_UNARY(cbrt)
MOS_MATH_UNARY(sqrt)
MOS_MATH_UNARY(fabs)
MOS_MATH_UNARY(ceil)
MOS_MATH_UNARY(floor)
MOS_MATH_UNARY(nearbyint)
MOS_MATH_UNARY(rint)
MOS_MATH_UNARY(round)
MOS_MATH_UNARY(trunc)
MOS_MATH_UNARY(erf)
MOS_MATH_UNARY(erfc)
MOS_MATH_UNARY(lgamma)
MOS_MATH_UNARY(tgamma)
MOS_MATH_BINARY(atan2)
MOS_MATH_BINARY(hypot)
MOS_MATH_BINARY(pow)
MOS_MATH_BINARY(copysign)
MOS_MATH_BINARY(fdim)
MOS_MATH_BINARY(fmax)
MOS_MATH_BINARY(fmin)
MOS_MATH_BINARY(fmod)
MOS_MATH_BINARY(remainder)
MOS_MATH_BINARY(nextafter)
#undef MOS_MATH_UNARY
#undef MOS_MATH_BINARY
#define MOS_MATH_EXTRA(T,S) \
 T frexp##S(T,int*); T ldexp##S(T,int); T scalbn##S(T,int); T scalbln##S(T,long); \
 T modf##S(T,T*); T remquo##S(T,T,int*); T nexttoward##S(T,long double); \
 T fma##S(T,T,T); int ilogb##S(T); long lrint##S(T); long lround##S(T); \
 long long llrint##S(T); long long llround##S(T); T nan##S(const char*);
MOS_MATH_EXTRA(float,f)
MOS_MATH_EXTRA(double,)
MOS_MATH_EXTRA(long double,l)
#undef MOS_MATH_EXTRA
#endif
#endif
