/* Linked into each MCC SDK executable, not the terminal PD. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include <microos.h>
#include <limits.h>
typedef uint32_t (*dispatch_fn)(uint32_t, uint32_t);
extern uint32_t mcc_linked_program(uint32_t arg, uint32_t *scratch, dispatch_fn call);
static uint32_t dispatch(uint32_t arg, uint32_t op) {
    int x=(int32_t)arg;
    switch(op){
    case 1: return x==INT_MIN?arg:(uint32_t)abs(x);
    case 2: return (uint32_t)rand();
    case 3: srand(arg); return 0;
    case 4: return (uint32_t)toupper(x);
    case 5: return (uint32_t)tolower(x);
    case 6: return (uint32_t)!!isdigit(x);
    case 7: return (uint32_t)!!isalpha(x);
    case 8: return mos_argument();
    case 9: { time_t t=time(NULL); return t<0||t>INT_MAX?UINT32_MAX:(uint32_t)t; }
    default: return 0;
    }
}
int main(void){
    uint32_t scratch[640]={0};
    uint32_t result=mcc_linked_program(mos_argument(),scratch,dispatch);
    unsigned end=scratch[0];
    if(end<2||end>256||(end&1)) {puts("[C] invalid output records");return 1;}
    for(unsigned i=2;i<end;i+=2){
        if(scratch[i]==1)printf("%d\n",(int32_t)scratch[i+1]);
        else if(scratch[i]==2)putchar((int)scratch[i+1]);
    }
    if(scratch[1])puts("[C] runtime limit, array bounds or division by zero");
    return (int32_t)result;
}
