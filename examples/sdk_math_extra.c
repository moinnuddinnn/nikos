#include <stdio.h>
#include <math.h>
int main(void){
    volatile double x=12.75;
    double whole; int exponent;
    double fraction=modf(x,&whole), mantissa=frexp(x,&exponent);
    printf("whole=%.2f fraction=%.2f\n",whole,fraction);
    printf("mantissa=%.6f exponent=%d\n",mantissa,exponent);
    printf("reconstructed=%.2f\n",ldexp(mantissa,exponent));
    printf("remainder=%.2f\n",fmod(x,2.5));
    printf("min=%.2f max=%.2f\n",fmin(x,2),fmax(x,2));
    if(nextafter(1,2)<=1)return 1;
    puts("Math extensions OK");
    return 0;
}
