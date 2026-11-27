/* Separate preallocated domain for trusted, freestanding native C functions.
 * Dedicated filesystem service channel; no direct hardware access. The worker is NOT a security sandbox for
 * hostile machine code. A child fault is handled by app_manager. */
#include <microkit.h>
#include "app_protocol.h"
#include "app_utils.h"
#include "trusted_elf.h"
uintptr_t trusted_mailbox_vaddr=0;
uintptr_t trusted_exec_vaddr=0;
uintptr_t trusted_data_vaddr=0;
uintptr_t sdk_fs_client_vaddr=0;
#ifdef __aarch64__
static void sdk_fs_call(mos_fs_request_t *r){
    mos_fs_request_t *m=(mos_fs_request_t*)sdk_fs_client_vaddr;
    if(!m){r->status=MOS_FE_IO;r->result=0;return;}
    *m=*r;
    __asm__ volatile("dmb ish":::"memory");
    microkit_msginfo reply=microkit_ppcall(MOS_FS_CHANNEL,microkit_msginfo_new(0,0));
    __asm__ volatile("dmb ish":::"memory");
    if(microkit_msginfo_get_label(reply)){r->status=MOS_FE_IO;r->result=0;return;}
    *r=*m;
}
static int64_t sdk_wall_time(void){
    microkit_msginfo r=microkit_ppcall(2,microkit_msginfo_new(0,0));
    if(microkit_msginfo_get_label(r)||microkit_msginfo_get_count(r)!=1)return -1;
    return (int64_t)microkit_mr_get(0);
}
static void sdk_fs_reset(void){mos_fs_request_t r={.op=MOS_FS_RESET};sdk_fs_call(&r);}
#endif
static uint32_t handled;
static union { uint32_t words[MOS_SDK_BYTES/sizeof(uint32_t)]; mos_sdk_io_t io; } scratch_storage __attribute__((aligned(4096)));
#define scratch (scratch_storage.words)
void init(void){handled=0;microkit_dbg_puts("[TRUSTED] native C worker ready\n");}
void notified(microkit_channel ch){
    if(ch!=0)return;
    app_worker_mailbox_t *m=(app_worker_mailbox_t*)trusted_mailbox_vaddr;
    uint32_t seq=__atomic_load_n(&m->request_seq,__ATOMIC_ACQUIRE);
    if(seq==handled)return;
    handled=seq;
    const char *p=m->args;
    int64_t n,x;
    if(!parse_int(&p,&n)||!parse_int(&p,&x)||(*p && (*p!=' ' || p[1]!='/' || str_length(p+1)>=MOS_FS_PATH))||n<132||n>TRUSTED_ELF_MAX||x<0||x>10000 || !trusted_elf_valid((const uint8_t*)trusted_exec_vaddr,(unsigned)n)){
        str_copy(m->reply,APP_REPLY_CAP,"trusted: invalid image or argument\n");
    }else{
        for(unsigned i=0;i<MOS_SDK_BYTES/sizeof(uint32_t);i++)scratch[i]=0;
#ifdef __aarch64__
        uintptr_t start=trusted_exec_vaddr;
        bool v2=sdk2_image((const uint8_t*)start);
        if(v2) {
            if(!trusted_sdk2_prepare((const uint8_t*)start,(unsigned)n,(uint8_t*)trusted_data_vaddr,SDK2_DATA_SIZE)) {
                str_copy(m->reply,APP_REPLY_CAP,"[SDK] invalid data segment\n"); goto done;
            }
        } else {
            for(unsigned i=0;i<SDK2_DATA_SIZE;i++) ((uint8_t*)trusted_data_vaddr)[i]=0;
        }
        for(uintptr_t a=start;a<start+(uintptr_t)n;a+=64u) __asm__ volatile("ic ivau, %0"::"r"(a):"memory");
        __asm__ volatile("dsb ish\n isb":::"memory");
        uint32_t (*fn)(uint32_t,uint32_t*)=(uint32_t(*)(uint32_t,uint32_t*))(start+(v2?SDK2_ENTRY:TRUSTED_ENTRY));
        bool is_sdk=v2||sdk_image((const uint8_t*)start);
        if(is_sdk){scratch_storage.io.fs_call=sdk_fs_call;scratch_storage.io.wall_time=sdk_wall_time;sdk_fs_reset();}
        if(*p){
            if(!v2){str_copy(m->reply,APP_REPLY_CAP,"[SDK] input requires ABI v2\n");goto done;}
            mos_fs_request_t input={.op=MOS_FS_OPEN,.flags=MOS_FS_READ};
            str_copy(input.path,sizeof input.path,p+1);sdk_fs_call(&input);
            if(input.status||!input.result){str_copy(m->reply,APP_REPLY_CAP,"[SDK] cannot open standard input\n");sdk_fs_reset();goto done;}
            scratch_storage.io.stdin_handle=input.result;
        }
        /* Every invocation starts with IEEE round-to-nearest and clear flags.
         * Restore the runner state after a normally returning application. */
        uint64_t fpcr,fpsr;
        __asm__ volatile("mrs %0, fpcr\n mrs %1, fpsr":"=r"(fpcr),"=r"(fpsr));
        __asm__ volatile("msr fpcr, xzr\n msr fpsr, xzr\n isb":::"memory");
        uint32_t result=fn((uint32_t)x,scratch);
        __asm__ volatile("msr fpcr, %0\n msr fpsr, %1\n isb"::"r"(fpcr),"r"(fpsr):"memory");
        if(is_sdk)sdk_fs_reset();
        if(v2||sdk_image((const uint8_t*)start)){
            const mos_sdk_io_t *o=&scratch_storage.io;
            m->reply[0]=0;
            if(o->length>MOS_SDK_OUTPUT)str_copy(m->reply,APP_REPLY_CAP,"[SDK] invalid output length\n");
            else {
                for(unsigned i=0;i<o->length;i++){unsigned char v=(unsigned char)o->output[i];m->reply[i]=(v==10||v==9||(v>=32&&v<=126))?(char)v:'?';}m->reply[o->length]=0;
                if(o->flags&1u)str_append(m->reply,APP_REPLY_CAP,"\n[SDK] output limit reached\n");
            }
            str_append(m->reply,APP_REPLY_CAP,"[SDK] exit status ");append_i64(m->reply,APP_REPLY_CAP,(int32_t)result);str_append(m->reply,APP_REPLY_CAP,"\n");
        }else if(mcc_image((const uint8_t*)start)){
            m->reply[0]=0;
            unsigned end=scratch[0];
            if(end<2||end>256||(end&1)){str_copy(m->reply,APP_REPLY_CAP,"[C] invalid output record count\n");}
            else {
                /* Keep space for completion status; suppress terminal controls. */
                for(unsigned i=2;i<end;i+=2){
                    if(scratch[i]==1){append_i64(m->reply,APP_REPLY_CAP-80,(int32_t)scratch[i+1]);str_append(m->reply,APP_REPLY_CAP-80,"\n");}
                    else if(scratch[i]==2){uint32_t v=scratch[i+1];char ch[2]={(v==10||v==9||(v>=32&&v<=126))?(char)v:'?',0};str_append(m->reply,APP_REPLY_CAP-80,ch);}
                }
                if(str_length(m->reply)>=APP_REPLY_CAP-81)str_append(m->reply,APP_REPLY_CAP,"\n[C output truncated]\n");
                if(scratch[1])str_append(m->reply,APP_REPLY_CAP,"[C] runtime limit, array bounds or division by zero\n");
                str_append(m->reply,APP_REPLY_CAP,"[C] exit status ");append_i64(m->reply,APP_REPLY_CAP,(int32_t)result);str_append(m->reply,APP_REPLY_CAP,"\n");
            }
        }else{
        str_copy(m->reply,APP_REPLY_CAP,"trusted C returned ");
        append_u64(m->reply,APP_REPLY_CAP,result);
        str_append(m->reply,APP_REPLY_CAP,"; scratch[0]=");
        append_u64(m->reply,APP_REPLY_CAP,scratch[0]);
        str_append(m->reply,APP_REPLY_CAP,"\n");
        }
#else
        str_copy(m->reply,APP_REPLY_CAP,"Trusted execution requires AArch64\n");
#endif
    }
#ifdef __aarch64__
done:
#endif
    __atomic_store_n(&m->response_seq,seq,__ATOMIC_RELEASE);
    microkit_notify(0);
}
