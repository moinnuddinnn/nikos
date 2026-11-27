#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
int main(void){
    FILE *f=fopen("/projects/records.txt","w+");
    if(!f)return 1;
    if(fputs("Ada 42 2a\nAlan -7 ff\n",f)==EOF){fclose(f);return 2;}
    rewind(f);
    char name[16]; int score; unsigned hex;
    while(fscanf(f,"%15s %d %x",name,&score,&hex)==3){
        printf("%-8s %+04d %#06x\n",name,score,hex);
    }
    if(!feof(f)||ferror(f)||fclose(f))return 3;
    int n=0; unsigned code=0;
    if(sscanf("17 0x2a","%d %x",&n,&code)!=2)return 4;
    fprintf(stdout,"parsed=%d code=%u\n",n,code);
    char buf[24];snprintf(buf,sizeof buf,"%08x",code);
    if(strcmp(buf,"0000002a"))return 5;
    fprintf(stderr,"standard streams OK\n");
    if(getchar()!=EOF||!feof(stdin))return 6;
    int64_t big=0;
    if(sscanf("9223372036854775807","%" SCNd64,&big)!=1||big!=INT64_MAX)return 7;
    printf("int64=%" PRId64 "\n",big);
    puts("Formatted input and output OK");
    return 0;
}
