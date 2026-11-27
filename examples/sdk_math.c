#include <stdio.h>
#include <math.h>
#include <complex.h>
#include <microos.h>
int main(void){
    volatile double x=2.0;
    double complex z=3.0+4.0*I;
    printf("sqrt(2)=%.10f\n",sqrt(x));
    printf("1/3=%.10f\n",1.0/(x+1.0));
    printf("magnitude=%.2f\n",cabs(z));
    printf("floor=%.0f ceil=%.0f\n",floor(-2.3),ceil(-2.3));
    printf("argument root=%.6f\n",sqrt((double)mos_argument()));
    FILE *f=fopen("/projects/math-results.txt","w");
    if(!f)return 1;
    for(unsigned i=1;i<=4;i++)if(fprintf(f,"sqrt(%u)=%.6f\n",i,sqrt((double)i))<0){fclose(f);return 2;}
    return fclose(f)!=0;
}
