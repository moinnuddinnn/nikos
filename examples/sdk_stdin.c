#include <stdio.h>
int main(void){
    int a,b; char word[16];
    if(scanf("%d %d %15s",&a,&b,word)!=3){puts("Expected two integers and a word");return 1;}
    printf("sum=%d word=%s\n",a+b,word);
    int c; unsigned count=0;
    while((c=getchar())!=EOF)++count;
    if(ferror(stdin)||!feof(stdin))return 2;
    printf("remaining bytes=%u\n",count);
    FILE *f=fopen("/projects/in-report.tmp","w");if(!f)return 3;
    int bad=fprintf(f,"sum=%d\n",a+b)<0; if(fclose(f)||bad)return 4;
    /* Remove a previous report if it exists; rename never overwrites. */
    (void)remove("/projects/in-report.txt");
    if(rename("/projects/in-report.tmp","/projects/in-report.txt"))return 5;
    puts("Redirected standard input and file management OK");return 0;
}
