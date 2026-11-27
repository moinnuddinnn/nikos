#include <stdio.h>
#include <math.h>
int main(void){volatile double x=1.0,y=10.0;
 printf("sin(1)=%.10f\n",sin(x));
 printf("cos(1)=%.10f\n",cos(x));
 printf("log(10)=%.10f\n",log(y));
 return 0;
}
