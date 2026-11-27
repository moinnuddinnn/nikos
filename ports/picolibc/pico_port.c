/* Picolibc-only runtime: never mix Picolibc FILE objects with MicroLibC FILE.
 * Trusted single invocation. All device operations use runner callbacks. */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <setjmp.h>
#include <time.h>
#include "sdk_abi.h"
static mos_sdk_io_t *io;
static size_t heap_used;
static jmp_buf termination;
static int status;
static uint32_t handles[8];
#ifndef MOS_PICO_HOST_TEST
static char *empty_env[]={NULL};
char **environ=empty_env;
#endif
void mos_sdk_start(uint32_t arg){
#ifdef MOS_PICO_HOST_TEST
    extern mos_sdk_io_t *mos_pico_test_io;io=mos_pico_test_io;
#else
    __asm__ volatile("mov %0,x28":"=r"(io));
#endif
    io->length=0;io->flags=0;io->reserved=arg;io->error=0;heap_used=0;
    for(unsigned i=0;i<8;i++)handles[i]=0;
}
uint32_t mos_argument(void){return io->reserved;}
static int err(int n){errno=n;return -1;}
/* The wire errno values are independent of the upstream C library's numbering. */
static int convert(int n){switch(n){case MOS_FE_NOENT:return ENOENT;case MOS_FE_BADF:return EBADF;case MOS_FE_BUSY:return EBUSY;case MOS_FE_EXIST:return EEXIST;case MOS_FE_ISDIR:return EISDIR;case MOS_FE_INVAL:return EINVAL;case MOS_FE_MFILE:return EMFILE;case MOS_FE_NOSPC:return ENOSPC;case MOS_FE_NAMETOOLONG:return ENAMETOOLONG;default:return EIO;}}
static int call(mos_fs_request_t *r){if(!io||!io->fs_call)return err(EIO);r->status=MOS_FE_IO;r->result=0;io->fs_call(r);return r->status?err(convert(r->status)):0;}
static uint32_t handle(int fd){return fd>=3&&fd<11?handles[fd-3]:0;}
static int path_copy(char *out,const char *path){size_t n=strlen(path);if(n>=MOS_FS_PATH)return err(ENAMETOOLONG);memcpy(out,path,n+1);return 0;}
int open(const char *path,int flags,...){
    unsigned i=0;while(i<8&&handles[i])i++;if(i==8)return err(EMFILE);
    unsigned mode=0;switch(flags&O_ACCMODE){case O_RDONLY:mode=MOS_FS_READ;break;case O_WRONLY:mode=MOS_FS_WRITE;break;case O_RDWR:mode=MOS_FS_READ|MOS_FS_WRITE;break;default:return err(EINVAL);}
    /* O_EXCL cannot be implemented atomically with the current filesystem API. */
    if(flags&O_EXCL)return err(ENOSYS);
    if(flags&O_CREAT)mode|=MOS_FS_CREATE;
    if(flags&O_TRUNC)mode|=MOS_FS_TRUNC;
    if(flags&O_APPEND)mode|=MOS_FS_APPEND;
    /* MicroFS preserves arbitrary bytes and detects binary data on write. */
    mos_fs_request_t r={.op=MOS_FS_OPEN,.flags=mode};if(path_copy(r.path,path)||call(&r))return -1;
    if(!r.result)return err(EIO);
    handles[i]=r.result;return (int)i+3;
}
int close(int fd){uint32_t h=handle(fd);if(!h)return err(EBADF);mos_fs_request_t r={.op=MOS_FS_CLOSE,.handle=h};if(call(&r))return -1;handles[fd-3]=0;return 0;}
static ssize_t transfer(int fd,void *buf,size_t len,int writing){
    if(!len)return 0;
    unsigned char *p=buf;size_t done=0;
    if(writing&&(fd==1||fd==2)){
        if(!io)return err(EIO);
        size_t room=io->length<MOS_SDK_OUTPUT-1?MOS_SDK_OUTPUT-1-io->length:0;
        size_t count=len<room?len:room;memcpy(io->output+io->length,p,count);io->length+=(uint32_t)count;io->output[io->length]=0;
        if(count<len){io->flags|=1;errno=ENOSPC;return count?(ssize_t)count:-1;}return (ssize_t)count;
    }
    uint32_t h=fd==0&&!writing?(io?io->stdin_handle:0):handle(fd);
    if(!h)return fd==0&&!writing?0:err(EBADF);
    while(done<len){unsigned n=len-done>MOS_FS_CHUNK?MOS_FS_CHUNK:(unsigned)(len-done);mos_fs_request_t r={.op=writing?MOS_FS_PUT:MOS_FS_GET,.handle=h,.count=n};
        if(writing)memcpy(r.data,p+done,n);
        int rc=call(&r);if(r.result>n)return done?(ssize_t)done:err(EIO);
        if(!writing)memcpy(p+done,r.data,r.result);
        done+=r.result;if(rc)return done?(ssize_t)done:-1;if(r.result<n)break;
    }return (ssize_t)done;
}
ssize_t read(int fd,void *p,size_t n){return transfer(fd,p,n,0);}
ssize_t write(int fd,const void *p,size_t n){return transfer(fd,(void*)p,n,1);}
off_t lseek(int fd,off_t offset,int whence){uint32_t h=fd==0?(io?io->stdin_handle:0):handle(fd);if(!h)return err(EBADF);mos_fs_request_t r={.op=MOS_FS_SEEK,.handle=h,.offset=offset,.whence=(uint32_t)whence};if(call(&r))return -1;r.op=MOS_FS_TELL;if(call(&r))return -1;return (off_t)r.result;}
int isatty(int fd){return fd==1||fd==2||(fd==0&&io&&!io->stdin_handle);}
int fstat(int fd,struct stat *st){if(fd<0||(!handle(fd)&&fd>2))return err(EBADF);memset(st,0,sizeof *st);st->st_mode=fd<3?S_IFCHR:S_IFREG;st->st_blksize=MOS_FS_CHUNK;return 0;}
int unlink(const char *path){mos_fs_request_t r={.op=MOS_FS_REMOVE};if(path_copy(r.path,path))return -1;return call(&r);}
int remove(const char *path){return unlink(path);}
int rename(const char *a,const char *b){mos_fs_request_t r={.op=MOS_FS_RENAME};if(path_copy(r.path,a)||path_copy((char*)r.data,b))return -1;return call(&r);}
/* Picolibc's own allocator receives the runner's bounded private heap. */
void *sbrk(ptrdiff_t delta){size_t cap=MOS_SDK_BYTES-MOS_SDK_HEAP_OFFSET;if(delta<0){size_t n=(size_t)(-(delta+1))+1;if(n>heap_used){errno=ENOMEM;return (void*)-1;}unsigned char *old=(unsigned char*)io+MOS_SDK_HEAP_OFFSET+heap_used;heap_used-=n;return old;}if((size_t)delta>cap-heap_used){errno=ENOMEM;return (void*)-1;}unsigned char *old=(unsigned char*)io+MOS_SDK_HEAP_OFFSET+heap_used;heap_used+=(size_t)delta;return old;}
time_t time(time_t *out){time_t t=io&&io->wall_time?(time_t)io->wall_time():(time_t)-1;if(out)*out=t;return t;}
clock_t clock(void){return (clock_t)-1;}
int system(const char *s){if(!s)return 0;return err(ENOSYS);}
/* Upstream exit() owns atexit/stdio cleanup, then invokes this OS hook. */
_Noreturn void _exit(int value){status=value;longjmp(termination,1);}
extern int main(void);
int mos_sdk_main(void){if(setjmp(termination)==0)exit(main());return status;}
