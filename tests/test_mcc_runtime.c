#include <stdint.h>
#include <string.h>
#include "sdk_abi.h"
extern void mos_sdk_test_context(void *),mos_sdk_start(uint32_t);
extern int mos_sdk_main(void);
static unsigned char context[MOS_SDK_BYTES] __attribute__((aligned(16)));
static int64_t fake_clock(void){return 1709164800;}
/* Substitute the generated machine code only. Exercise real linked adapter and libc. */
uint32_t mcc_linked_program(uint32_t arg,uint32_t *s,uint32_t (*call)(uint32_t,uint32_t)){
    if(arg!=42 || call((uint32_t)-42,1)!=42 || call(109,4)!=77 || call(55,6)!=1 || call(0,8)!=42 || call(0,9)!=1709164800u) return 10;
    call(7,3);
    if(call(0,2)%100!=16 || call(0,2)%100!=33 || call(0,2)%100!=38)return 11;
    s[639]=123u; /* Highest compiler-local slot in the expanded scratch array. */
    s[0]=6;s[2]=1;s[3]=42;s[4]=2;s[5]='X';return 0;
}
int linked_adapter_test(void){memset(context,0,sizeof context);mos_sdk_test_context(context);mos_sdk_start(42);((mos_sdk_io_t*)context)->wall_time=fake_clock;return mos_sdk_main();}
const char *linked_adapter_output(void){return ((mos_sdk_io_t*)context)->output;}
