#ifndef MOS_SDK_COMPLEX_H
#define MOS_SDK_COMPLEX_H
#define complex _Complex
#define _Complex_I (__extension__ 1.0iF)
#define I _Complex_I
double creal(double complex);
double cimag(double complex);
double cabs(double complex);
#endif
