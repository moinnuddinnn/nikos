#include <stdio.h>
#include <string.h>
int main(void){
    FILE *f=fopen("/projects/sdk-results.txt","w");
    if(!f){puts("open for write failed");return 1;}
    for(int i=1;i<=10;i++)if(fprintf(f,"%d\n",i*i)<0){fclose(f);return 2;}
    if(fclose(f))return 3;
    f=fopen("/projects/sdk-results.txt","r");if(!f)return 4;
    char line[32];int lines=0;
    while(fgets(line,sizeof line,f)){printf("%s",line);lines++;}
    if(ferror(f)||!feof(f)||lines!=10){fclose(f);return 5;}
    if(fseek(f,0,SEEK_SET)||ftell(f)!=0||fgetc(f)!='1'){fclose(f);return 6;}
    if(fclose(f))return 7;
    puts("File written and read successfully!");return 0;
}
