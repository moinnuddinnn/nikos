/* Unbuffered MicroFS streams. Only the trusted SDK runner has the IPC callback. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include "sdk_fs.h"
struct mos_file { uint32_t handle; int eof, error; unsigned push; };
/* Standard streams: output captured; stdin optionally backed by a MicroFS handle. */
static struct mos_file standard[3];
FILE *const stdin=&standard[0], *const stdout=&standard[1], *const stderr=&standard[2];
static int is_standard(FILE *f){return f==stdin||f==stdout||f==stderr;}
extern mos_fs_call_t mos_sdk_fs_callback(void);
extern uint32_t mos_sdk_stdin_handle(void);
static void call(mos_fs_request_t *r){
    mos_fs_call_t cb=mos_sdk_fs_callback();
    r->status=EIO;r->result=0;
    if(cb)cb(r);
    if(r->status)errno=r->status;
}
static unsigned mode_flags(const char *mode){
    unsigned f;
    if(*mode=='r')f=MOS_FS_READ;
    else if(*mode=='w')f=MOS_FS_WRITE|MOS_FS_CREATE|MOS_FS_TRUNC;
    else if(*mode=='a')f=MOS_FS_WRITE|MOS_FS_CREATE|MOS_FS_APPEND;
    else return 0;
    unsigned plus=0,bin=0;
    for(++mode;*mode;mode++){
        if(*mode=='+'&&!plus){plus=1;f|=MOS_FS_READ|MOS_FS_WRITE;}
        else if(*mode=='b'&&!bin){bin=1;f|=MOS_FS_BINARY;}
        else return 0;
    }return f;
}
FILE *fopen(const char *restrict path,const char *restrict mode){
    unsigned flags=mode_flags(mode);size_t len=strlen(path);
    if(!flags){errno=EINVAL;return NULL;}
    if(len>=MOS_FS_PATH){errno=ENAMETOOLONG;return NULL;}
    FILE *f=malloc(sizeof *f);if(!f)return NULL;
    mos_fs_request_t r={.op=MOS_FS_OPEN,.flags=flags};memcpy(r.path,path,len+1);call(&r);
    if(r.status){free(f);return NULL;}
    f->handle=r.result;f->eof=f->error=0;f->push=0;return f;
}
int remove(const char *path){
    size_t n=strlen(path);if(n>=MOS_FS_PATH){errno=ENAMETOOLONG;return -1;}
    mos_fs_request_t r={.op=MOS_FS_REMOVE};memcpy(r.path,path,n+1);call(&r);return r.status?-1:0;
}
int rename(const char *from,const char *to){
    size_t n=strlen(from),m=strlen(to);if(n>=MOS_FS_PATH||m>=MOS_FS_PATH){errno=ENAMETOOLONG;return -1;}
    mos_fs_request_t r={.op=MOS_FS_RENAME};memcpy(r.path,from,n+1);memcpy(r.data,to,m+1);call(&r);return r.status?-1:0;
}
int fclose(FILE *f){if(is_standard(f)){errno=EBADF;return EOF;}mos_fs_request_t r={.op=MOS_FS_CLOSE,.handle=f->handle};call(&r);free(f);return r.status?EOF:0;}
static size_t transfer(void *buf,size_t size,size_t n,FILE *f,int writing){
    if(!size||!n)return 0;
    if(n>SIZE_MAX/size){errno=EINVAL;f->error=1;return 0;}
    size_t total=size*n,done=0;unsigned char *p=buf;
    if(is_standard(f)){
        if(writing && f!=stdin){while(done<total&&putchar(p[done])!=EOF)done++;if(done<total)f->error=1;}
        else if(!writing && f==stdin){
            if(f->push){p[done++]=(unsigned char)(f->push-1);f->push=0;}
            uint32_t h=mos_sdk_stdin_handle();
            while(done<total){
                if(!h){f->eof=1;break;}
                size_t remain=total-done;unsigned count=remain>MOS_FS_CHUNK?MOS_FS_CHUNK:(unsigned)remain;
                mos_fs_request_t r={.op=MOS_FS_GET,.handle=h,.count=count};call(&r);
                if(r.status||r.result>count){if(!r.status)errno=EIO;f->error=1;break;}
                memcpy(p+done,r.data,r.result);done+=r.result;
                if(r.result<count){f->eof=1;break;}
            }
        }
        else {errno=EBADF;f->error=1;}
        return done/size;
    }
    if(f->push){
        if(writing){mos_fs_request_t seek={.op=MOS_FS_SEEK,.handle=f->handle,.offset=-1,.whence=SEEK_CUR};call(&seek);if(seek.status){f->error=1;return 0;}}
        else p[done++]=(unsigned char)(f->push-1);
        f->push=0;
    }
    while(done<total){
        size_t remain=total-done;unsigned count=remain>MOS_FS_CHUNK?MOS_FS_CHUNK:(unsigned)remain;
        mos_fs_request_t r={.op=writing?MOS_FS_PUT:MOS_FS_GET,.handle=f->handle,.count=count};
        if(writing)memcpy(r.data,p+done,count);
        call(&r);
        if(r.result>count){errno=EIO;f->error=1;break;}
        if(!writing)memcpy(p+done,r.data,r.result);
        done+=r.result;
        if(r.status){f->error=1;break;}
        if(r.result<count){if(!writing)f->eof=1;else {errno=EIO;f->error=1;}break;}
    }return done/size;
}
size_t fread(void *restrict p,size_t s,size_t n,FILE *restrict f){return transfer(p,s,n,f,0);}
size_t fwrite(const void *restrict p,size_t s,size_t n,FILE *restrict f){return transfer((void*)p,s,n,f,1);}
int fseek(FILE *f,long offset,int whence){if(is_standard(f)){errno=EINVAL;return -1;}if(f->push&&whence==SEEK_CUR){if(offset==(-__LONG_MAX__-1L)){errno=EINVAL;return -1;}offset--;}mos_fs_request_t r={.op=MOS_FS_SEEK,.handle=f->handle,.offset=offset,.whence=(uint32_t)whence};call(&r);if(r.status)return -1;f->eof=0;f->push=0;return 0;}
long ftell(FILE *f){if(is_standard(f)){errno=EINVAL;return -1;}mos_fs_request_t r={.op=MOS_FS_TELL,.handle=f->handle};call(&r);return r.status?-1L:(long)r.result-(f->push?1:0);}
void rewind(FILE *f){(void)fseek(f,0,SEEK_SET);clearerr(f);}
int fgetc(FILE *f){unsigned char c;return fread(&c,1,1,f)==1?c:EOF;}
int ungetc(int c,FILE *f){if(c==EOF||f->push||f==stdout||f==stderr)return EOF;f->push=(unsigned)(unsigned char)c+1;f->eof=0;return (unsigned char)c;}
int getchar(void){return fgetc(stdin);}
int fgetpos(FILE *restrict f,fpos_t *restrict pos){long n=ftell(f);if(n<0)return -1;*pos=n;return 0;}
int fsetpos(FILE *f,const fpos_t *pos){return fseek(f,*pos,SEEK_SET);}
int fputc(int c,FILE *f){unsigned char b=(unsigned char)c;return fwrite(&b,1,1,f)==1?b:EOF;}
char *fgets(char *restrict b,int n,FILE *restrict f){
    if(n<=0){errno=EINVAL;return NULL;}
    int i=0;while(i<n-1){int c=fgetc(f);if(c==EOF)break;b[i++]=(char)c;if(c=='\n')break;}
    if(f->error||(!i&&n>1))return NULL;
    b[i]=0;return b;
}
int fputs(const char *restrict s,FILE *restrict f){size_t n=strlen(s);return fwrite(s,1,n,f)==n?0:EOF;}
int feof(FILE *f){return f->eof;}
int ferror(FILE *f){return f->error;}
void clearerr(FILE *f){f->eof=f->error=0;}
/* Writes go straight to filesystem RAM. Disk checkpointing is explicit sync. */
int fflush(FILE *f){(void)f;return 0;}
int vfprintf(FILE *restrict f,const char *restrict fmt,va_list ap){
    char local[128];va_list copy;va_copy(copy,ap);int n=vsnprintf(local,sizeof local,fmt,copy);va_end(copy);
    if(n<0){errno=EINVAL;f->error=1;return -1;}
    if((size_t)n<sizeof local)return fwrite(local,1,(size_t)n,f)==(size_t)n?n:-1;
    if(n>16383){errno=ENOSPC;f->error=1;return -1;}
    char *b=malloc((size_t)n+1);if(!b){f->error=1;return -1;}
    va_copy(copy,ap);int written=vsnprintf(b,(size_t)n+1,fmt,copy);va_end(copy);
    int result=written==n&&fwrite(b,1,(size_t)n,f)==(size_t)n?n:-1;free(b);return result;
}
int fprintf(FILE *restrict f,const char *restrict fmt,...){va_list ap;va_start(ap,fmt);int n=vfprintf(f,fmt,ap);va_end(ap);return n;}
