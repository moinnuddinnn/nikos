#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <microos.h>
int main(void) {
    char *text=malloc(64);
    if(!text)return 1;
    strcpy(text,"MicroLibC");
    strcat(text," SDK");
    printf("%s: %zu bytes\n",text,strlen(text));
    char *stop;
    long n=strtol("0x2a",&stop,0);
    printf("parsed=%ld, hex=%x\n",n,(unsigned)n);
    int *a=calloc(5,sizeof *a);
    if(!a){free(text);return 2;}
    unsigned sum=0;
    for(int i=0;i<5;i++){a[i]=i*i;sum+=(unsigned)a[i];}
    printf("sum=%u, argument=%u\n",sum,mos_argument());
    printf("upper=%c\n",toupper('m'));
    free(a);free(text);
    return 0;
}
