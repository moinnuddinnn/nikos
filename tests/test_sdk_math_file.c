#include <stdio.h>
#include <string.h>
int sdk_math_file_check(void){
 char b[128]; FILE *f=fopen("/projects/math-results.txt","r");if(!f)return 1;
 size_t n=fread(b,1,sizeof b-1,f);b[n]=0;int result=fclose(f);
 return result||strcmp(b,"sqrt(1)=1.000000\nsqrt(2)=1.414214\nsqrt(3)=1.732051\nsqrt(4)=2.000000\n");
}
