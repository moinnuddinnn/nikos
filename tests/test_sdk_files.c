/* Actual SDK library and filesystem server linked into a host test DSO. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <microkit.h>
#include "sdk_abi.h"
#include "fs_protocol.h"
#include "block_protocol.h"
extern uintptr_t fs_mailbox_vaddr,block_mailbox_vaddr,sdk_fs_server_vaddr;
extern void init(void),notified(microkit_channel);
extern microkit_msginfo protected(microkit_channel,microkit_msginfo);
extern void mos_sdk_test_context(void*),mos_sdk_start(uint32_t);
static union { uint64_t align; unsigned char buf[MOS_SDK_BYTES]; } context __attribute__((aligned(16)));
static fs_mailbox_t term;
static block_mailbox_t block;
static mos_fs_request_t shared;
void microkit_notify(microkit_channel ch){(void)ch;}
void microkit_dbg_puts(const char *s){(void)s;}
void microkit_irq_ack(microkit_channel ch){(void)ch;}
static void request(mos_fs_request_t *r){shared=*r;microkit_msginfo m=protected(MOS_FS_SERVER_CHANNEL,0);*r=shared;if(m)r->status=EIO;}
void sdk_files_setup(void){
    fs_mailbox_vaddr=(uintptr_t)&term;block_mailbox_vaddr=(uintptr_t)&block;sdk_fs_server_vaddr=(uintptr_t)&shared;
    init();block.status=BLOCK_ERR_NO_DEVICE;block.response_seq=block.request_seq;notified(1);
    strcpy(term.operation,"mkdir");strcpy(term.path,"/projects");term.request_seq=1;notified(0);
    memset(context.buf,0,sizeof context.buf);mos_sdk_test_context(context.buf);mos_sdk_start(0);
    ((mos_sdk_io_t*)context.buf)->fs_call=request;
}
const char *sdk_files_output(void){return ((mos_sdk_io_t*)context.buf)->output;}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int sdk_files_edges(void){
    FILE *f=fopen("/projects/data.bin","wb+");CHECK(f);
    unsigned char a[700],b[700];for(unsigned i=0;i<700;i++)a[i]=(unsigned char)i;
    CHECK(fwrite(a,7,100,f)==100);CHECK(ftell(f)==700);
    CHECK(fseek(f,0,SEEK_SET)==0);CHECK(fread(b,1,700,f)==700);CHECK(!memcmp(a,b,700));CHECK(!feof(f));
    CHECK(fgetc(f)==EOF && feof(f));rewind(f);CHECK(!feof(f)&&!ferror(f));
    CHECK(fseek(f,-1,SEEK_SET)==-1 && errno==EINVAL);CHECK(fseek(f,2,SEEK_END)==0);CHECK(fputc(42,f)==42);
    CHECK(fseek(f,-3,SEEK_END)==0);CHECK(fgetc(f)==0&&fgetc(f)==0&&fgetc(f)==42);CHECK(fclose(f)==0);
    f=fopen("/projects/data.bin","ab+");CHECK(f);CHECK(fseek(f,0,SEEK_SET)==0);CHECK(fputc(7,f)==7);CHECK(ftell(f)==704);CHECK(fclose(f)==0);
    f=fopen("/projects/data.bin","rb");CHECK(f);CHECK(fputc(1,f)==EOF && ferror(f)&&errno==EBADF);clearerr(f);CHECK(!ferror(f));CHECK(fclose(f)==0);
    CHECK(!fopen("/projects/notthere","r")&&errno==ENOENT);CHECK(!fopen("/projects","r")&&errno==EISDIR);
    f=fopen("/projects/full.bin","wb");CHECK(f);CHECK(fseek(f,16382,SEEK_SET)==0);CHECK(fwrite(a,1,4,f)==1&&errno==ENOSPC&&ferror(f));CHECK(fclose(f)==0);
    FILE *h[8];for(int i=0;i<8;i++){h[i]=fopen("/projects/data.bin","r");CHECK(h[i]);}CHECK(!fopen("/projects/data.bin","r")&&errno==EMFILE);for(int i=0;i<8;i++)CHECK(fclose(h[i])==0);
    return 0;
}
void sdk_test_input(const char *path){
 mos_sdk_io_t *io=(mos_sdk_io_t*)context.buf;
 if(io->stdin_handle){mos_fs_request_t r={.op=MOS_FS_CLOSE,.handle=io->stdin_handle};request(&r);io->stdin_handle=0;}
 mos_fs_request_t r={.op=MOS_FS_OPEN,.flags=MOS_FS_READ};strcpy(r.path,path);request(&r);if(!r.status)io->stdin_handle=r.result;
}
