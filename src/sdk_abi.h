#ifndef MOS_SDK_ABI_H
#define MOS_SDK_ABI_H
#include <stdint.h>
#include "sdk_fs.h"
#define MOS_SDK_BYTES 65536u
#define MOS_SDK_OUTPUT 896u
#define MOS_SDK_HEAP_OFFSET 1024u
#define MOS_SDK_MARKER 0x3931534du /* MS19 */
typedef struct { uint32_t length, flags; int32_t error; uint32_t reserved; char output[MOS_SDK_OUTPUT]; mos_fs_call_t fs_call; int64_t (*wall_time)(void); uint32_t stdin_handle; } mos_sdk_io_t;
_Static_assert(sizeof(mos_sdk_io_t)<=MOS_SDK_HEAP_OFFSET,"SDK context fits before heap");
#endif
