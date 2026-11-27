#ifndef MOS_SDK_FS_H
#define MOS_SDK_FS_H
#include <stdint.h>
#define MOS_FS_CHANNEL 1u
#define MOS_FS_SERVER_CHANNEL 2u
#define MOS_FS_CHUNK 512u
#define MOS_FS_PATH 96u
#define MOS_FS_READ 1u
#define MOS_FS_WRITE 2u
#define MOS_FS_CREATE 4u
#define MOS_FS_TRUNC 8u
#define MOS_FS_APPEND 16u
#define MOS_FS_BINARY 32u
#define MOS_FS_FLAGS 63u
enum { MOS_FS_RESET=1, MOS_FS_OPEN, MOS_FS_CLOSE, MOS_FS_GET, MOS_FS_PUT, MOS_FS_SEEK, MOS_FS_TELL, MOS_FS_REMOVE, MOS_FS_RENAME };
/* Errors use the SDK's errno numbers, with status=0 for success. */
enum { MOS_FE_NOENT=2, MOS_FE_IO=5, MOS_FE_BADF=9, MOS_FE_BUSY=16, MOS_FE_EXIST=17, MOS_FE_ISDIR=21,
       MOS_FE_INVAL=22, MOS_FE_MFILE=24, MOS_FE_NOSPC=28, MOS_FE_NAMETOOLONG=36 };
typedef struct {
    uint32_t op, handle, flags, count, whence;
    int64_t offset;
    int32_t status;
    uint32_t result;
    char path[MOS_FS_PATH];
    unsigned char data[MOS_FS_CHUNK];
} mos_fs_request_t;
typedef void (*mos_fs_call_t)(mos_fs_request_t *);
_Static_assert(sizeof(mos_fs_request_t)<=4096,"SDK filesystem request fits one page");
#endif
