#include <stdint.h>
#include <string.h>
#include <time.h>
#include "sdk_abi.h"
extern void mos_sdk_test_context(void *),mos_sdk_start(uint32_t);
extern int mos_sdk_main(void);
static unsigned char context[MOS_SDK_BYTES] __attribute__((aligned(16)));
static int64_t fake_clock(void){return 1709164800;}
int runtime_demo(unsigned arg){memset(context,0,sizeof context);mos_sdk_test_context(context);mos_sdk_start(arg);((mos_sdk_io_t*)context)->wall_time=fake_clock;return mos_sdk_main();}
const char *runtime_output(void){return ((mos_sdk_io_t*)context)->output;}
