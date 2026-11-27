#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void){
    char *p=malloc(32);
    if(!p)return 1;
    strcpy(p,"Picolibc");
    puts(p); free(p);
    FILE *f=fopen("/projects/pico.txt","wb");
    if(!f)return 2;
    if(fputs("Upstream stdio\n",f)<0 || fclose(f))return 3;
    f=fopen("/projects/pico.txt","rb"); if(!f)return 4;
    char line[32]; if(!fgets(line,sizeof line,f)||fclose(f))return 5;
    if(strcmp(line,"Upstream stdio\n"))return 6;
    puts("Picolibc file I/O OK");return 0;
}
