/* Test the actual OS shim with a fake filesystem transport, not Picolibc. */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include "sdk_abi.h"
static union { _Alignas(16) unsigned char bytes[MOS_SDK_BYTES]; mos_sdk_io_t io; } mem;
mos_sdk_io_t *mos_pico_test_io=&mem.io;
void mos_sdk_start(uint32_t);
uint32_t mos_argument(void);
int p_open(const char*,int,...),p_close(int),p_remove(const char*),p_rename(const char*,const char*);
ssize_t p_read(int,void*,size_t),p_write(int,const void*,size_t);
off_t p_lseek(int,off_t,int);
void *p_sbrk(ptrdiff_t);
static unsigned char bytes[1024]; static unsigned pos,len,closed,renamed,removed;
static void transport(mos_fs_request_t *r){r->status=0;r->result=0;
 switch(r->op){case MOS_FS_OPEN:assert(!strcmp(r->path,"/projects/file"));pos=0;r->result=99;if(r->flags&MOS_FS_TRUNC)len=0;break;
 case MOS_FS_PUT:assert(r->handle==99&&r->count<=512&&pos+r->count<=sizeof bytes);memcpy(bytes+pos,r->data,r->count);pos+=r->count;if(pos>len)len=pos;r->result=r->count;break;
 case MOS_FS_GET:assert(r->handle==99);r->result=r->count<len-pos?r->count:len-pos;memcpy(r->data,bytes+pos,r->result);pos+=r->result;break;
 case MOS_FS_SEEK:assert(r->handle==99&&r->offset>=0&&(unsigned)r->offset<=len);pos=(unsigned)r->offset;break;
 case MOS_FS_TELL:r->result=pos;break;
 case MOS_FS_CLOSE:closed++;break;
 case MOS_FS_REMOVE:removed++;break;
 case MOS_FS_RENAME:assert(!strcmp((char*)r->data,"/projects/new"));renamed++;break;
 default:assert(0);}}
int main(void){mem.io.fs_call=transport;mos_sdk_start(42);assert(mos_argument()==42);
 char in[700],out[700];for(unsigned i=0;i<700;i++)in[i]=(char)i;
 assert(p_open("/projects/file",O_RDWR|O_CREAT|O_TRUNC)==3);
 assert(p_write(3,in,700)==700);assert(p_lseek(3,0,SEEK_SET)==0);
 assert(p_read(3,out,700)==700&&!memcmp(in,out,700));assert(p_read(3,out,1)==0);
 assert(p_close(3)==0&&closed==1);assert(p_read(3,out,1)==-1&&errno==EBADF);
 assert(p_rename("/projects/file","/projects/new")==0&&renamed==1);assert(p_remove("/projects/new")==0&&removed==1);
 assert(p_write(1,"hello",5)==5&&!strcmp(mem.io.output,"hello"));assert(p_read(0,out,1)==0);
 mem.io.stdin_handle=99;pos=0;assert(p_read(0,out,700)==700&&!memcmp(in,out,700));
 assert(p_sbrk(16)==mem.bytes+MOS_SDK_HEAP_OFFSET);assert(p_sbrk(0)==mem.bytes+MOS_SDK_HEAP_OFFSET+16);assert(p_sbrk(-16)==mem.bytes+MOS_SDK_HEAP_OFFSET+16);
 assert(p_sbrk(MOS_SDK_BYTES)==(void*)-1&&errno==ENOMEM);
 puts("PASS: upstream SDK OS adapter: chunked I/O, file positions, stdin, output, bounded heap, rename/remove");return 0;}
