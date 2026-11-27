#ifndef MOS_SDK_ERRNO_H
#define MOS_SDK_ERRNO_H
#define ENOENT 2
#define EIO 5
#define EBADF 9
#define EBUSY 16
#define EEXIST 17
#define EISDIR 21
#define EMFILE 24
#define ENOSPC 28
#define ENAMETOOLONG 36
#define EDOM 33
#define ERANGE 34
#define EILSEQ 84
#define EINVAL 22
#define ENOMEM 12
int *mos_errno_location(void);
#define errno (*mos_errno_location())
#endif
