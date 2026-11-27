#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <setjmp.h>
#include <signal.h>
#include <locale.h>
#include <assert.h>
#include <string.h>
#include <microos.h>
static jmp_buf recovery;
static volatile int handled;
static void handler(int n){handled=n;}
static void cleanup(void){puts("atexit: cleanup called");}
int main(void){
    time_t now=time(NULL);struct tm *utc=gmtime(&now);char text[40];
    if(now==(time_t)-1||!utc||!strftime(text,sizeof text,"%Y-%m-%d %H:%M:%S %Z",utc))return 1;
    printf("UTC: %s\n",text);
    printf("locale=%s decimal=%s\n",setlocale(LC_ALL,NULL),localeconv()->decimal_point);
    assert(atexit(cleanup)==0);
    assert(signal(SIGINT,handler)!=SIG_ERR);
    assert(raise(SIGINT)==0);printf("signal=%d\n",handled);
    int value=setjmp(recovery);if(value==0)longjmp(recovery,7);
    printf("recovered=%d\n",value);
    if(mos_argument()==1)assert(value==0);
    if(mos_argument()==2)exit(42);
    if(mos_argument()==3)_Exit(23);
    return 0;
}
