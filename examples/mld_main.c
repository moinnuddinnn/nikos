#include <stdio.h>
#include <stdlib.h>
#include <microos.h>
int sum_squares(const int *, unsigned);
extern int bias;
extern unsigned visits;
extern int *bias_pointer;
int main(void){
    int *a=malloc(5*sizeof *a);
    if(!a)return 1;
    for(unsigned i=0;i<5;i++)a[i]=(int)i+1;
    int total=sum_squares(a,5);
    printf("sum=%d bias=%d visits=%u\n",total,bias,visits);
    printf("result=%d argument=%u\n",total+bias,mos_argument());
    free(a);
    if(total!=55||bias!=7||visits!=1||bias_pointer!=&bias)return 2;
    FILE *f=fopen("/projects/mld-results.txt","w");
    if(!f)return 3;
    int written=fprintf(f,"result=%d\n",total+*bias_pointer);
    int closed=fclose(f);
    if(written<0||closed)return 4;
    puts("Module linkage and file I/O OK");
    return 0;
}
