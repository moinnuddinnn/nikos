/* Host integration test of REAL filesystem+terminal C source with event-driven
 * simulated seL4 notification delivery and a byte-addressable RAM block disk.
 * The actual VirtIO MMIO driver and QEMU timing are not covered by this test.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ring.h"
#include "fs_protocol.h"
#include "block_protocol.h"
#include "python_protocol.h"
#include "app_protocol.h"
#include "trusted_elf.h"
#include "sdk_fs.h"
#include <microkit.h>
extern uintptr_t sdk_fs_server_vaddr;
extern microkit_msginfo protected(microkit_channel,microkit_msginfo);
static mos_fs_request_t sdk_req;
extern uintptr_t app_mailbox_vaddr, trusted_code_vaddr;
static app_mailbox_t am;
static uint8_t code_page[TRUSTED_CODE_MAP_SIZE];
extern uintptr_t python_mailbox_vaddr, python_worker_mailbox_vaddr;
extern void python_worker_init(void), python_worker_notified(int);
static python_mailbox_t pm;
static unsigned python_calls;

extern uintptr_t fs_server_mailbox_vaddr;
extern uintptr_t fs_server_block_mailbox_vaddr;
extern uintptr_t fs_mailbox_vaddr;
extern uintptr_t rx_ring_vaddr;
extern uintptr_t tx_ring_vaddr;
extern void fs_server_init(void);
extern void fs_server_notified(int ch);
extern void terminal_init(void);
extern void terminal_notified(int ch);

static ring_t rx, tx;
static fs_mailbox_t fm;
static block_mailbox_t bm;
static uint8_t disk[65536][BLOCK_SIZE];
static char output[4096];
static unsigned notify_counts[4];
static unsigned block_ops = 0;
static unsigned output_used;
static unsigned block_last_seq = 0;

enum { P_NONE = 0, P_FS = 1, P_TERM = 2, P_PY=3 };
enum { E_FS = 1, E_TERM = 2, E_BLOCK = 3, E_PY=4, E_APP=5 };
static int current_pd = P_NONE;
typedef struct {int target;int ch;} event_t;
static event_t events[65536];
static unsigned ev_tail, ev_head;

static void check(bool condition, const char *message)
{
    if (!condition) {fprintf(stderr, "FAILED: %s\nlast output:\n%s\n", message, output);exit(1);}
}
void microkit_notify(int ch)
{
    event_t e;
    if (current_pd == P_FS) {
        e = (ch == 0) ? (event_t){E_TERM,1} : (event_t){E_BLOCK,0};
    } else if (current_pd == P_TERM) {
        if (ch == 0) return; /* UART output handled by drain() */
        e = ch==3?(event_t){E_PY,0}:ch==2?(event_t){E_APP,0}:(event_t){E_FS,0};
    } else if(current_pd==P_PY){
        e=(event_t){E_TERM,3};
    } else {fprintf(stderr,"Unexpected callback from %d\n",current_pd);exit(1);}
    check(ev_head + 1 < sizeof(events)/sizeof(events[0]), "event queue overflow");
    events[ev_head++] = e;
    notify_counts[current_pd]++;
}
void microkit_dbg_puts(const char *str) {(void)str;}
void microkit_irq_ack(int ch) {(void)ch;}
static void run_block(void)
{
    uint32_t seq = bm.request_seq;
    if (seq == block_last_seq) return;
    block_last_seq = seq;
    ++block_ops;
    bm.status = BLOCK_OK;
    bm.capacity = 65536u;
    if (bm.sector >= 65536u) bm.status = BLOCK_ERR_RANGE;
    else if (bm.operation == BLOCK_READ) memcpy(bm.data,disk[bm.sector],BLOCK_SIZE);
    else if (bm.operation == BLOCK_WRITE) memcpy(disk[bm.sector],bm.data,BLOCK_SIZE);
    else bm.status = BLOCK_ERR_IO;
    bm.response_seq = seq;
    check(ev_head + 1 < sizeof(events)/sizeof(events[0]), "event queue overflow after block");
    events[ev_head++] = (event_t){E_FS,1};
}
static void pump(void)
{
    unsigned steps = 0;
    while (ev_tail != ev_head) {
        check(++steps < 40000, "runaway event loop");
        event_t e=events[ev_tail++];
        if (e.target == E_FS) {
            current_pd = P_FS;
            fs_server_notified(e.ch);
        } else if (e.target == E_TERM) {
            current_pd = P_TERM;
            terminal_notified(e.ch);
        } else if(e.target==E_PY){
            current_pd=P_PY;python_worker_notified(e.ch);
        } else if(e.target==E_APP){
            unsigned n=0;check(sscanf(am.args,"%u",&n)==1 && trusted_elf_valid(code_page,n) && (mcc_image(code_page)||sdk_image(code_page)||sdk2_image(code_page)),"MCC/SDK ELF delivered to app manager");
            strcpy(am.reply,"[C test transport] native execution not performed\n");am.response_seq=am.request_seq;current_pd=P_TERM;terminal_notified(2);
        } else if (e.target == E_BLOCK) {
            current_pd = P_NONE;
            run_block();
        }
    }
    ev_head = ev_tail = 0;
    current_pd = P_NONE;
}
static void drain(void)
{
    output_used=0;
    uint8_t b;
    while (ring_pop(&tx,&b)) {
        if(output_used+1 < sizeof(output)) output[output_used++] = (char)b;
    }
    output[output_used]='\0';
}
static void boot(void)
{
    memset(&rx,0,sizeof(rx));
    memset(&tx,0,sizeof(tx));
    memset(&fm,0,sizeof(fm));
    memset(&bm,0,sizeof(bm));
    memset(&pm,0,sizeof(pm));memset(&am,0,sizeof(am));
    app_mailbox_vaddr=(uintptr_t)&am;trusted_code_vaddr=(uintptr_t)code_page;
    python_mailbox_vaddr=python_worker_mailbox_vaddr=(uintptr_t)&pm;
    memset(&events,0,sizeof(events));
    ev_head=ev_tail=0;
    block_last_seq=0;
    fs_server_mailbox_vaddr = (uintptr_t)&fm;
    fs_server_block_mailbox_vaddr = (uintptr_t)&bm;
    fs_mailbox_vaddr = (uintptr_t)&fm;
    rx_ring_vaddr = (uintptr_t)&rx;
    tx_ring_vaddr = (uintptr_t)&tx;
    current_pd=P_FS;
    fs_server_init();
    current_pd=P_TERM;
    terminal_init();
    pump();
    drain();
    check(strstr(output,"MICRO-OS v2.0-preview")!=NULL,"boot banner v2.0-preview");
}
static void keys(const char *input,const char *expected)
{
    for(const char *p=input;*p;++p) check(ring_push(&rx,(uint8_t)*p),"editor rx push");
    current_pd=P_TERM;terminal_notified(0);pump();drain();
    if(expected)check(strstr(output,expected)!=NULL,expected);
}
static void command(const char *input,const char *expected)
{
    for(const char *p=input;*p;++p) check(ring_push(&rx,(uint8_t)*p),"rx push");
    check(ring_push(&rx,(uint8_t)'\r'),"rx enter");
    current_pd=P_TERM;
    terminal_notified(0);
    pump();
    drain();
    if(!strstr(output,expected)) {
        fprintf(stderr,"command `%s` expected `%s` got:\n%s\n",input,expected,output);
        exit(1);
    }
    check(strstr(output,"micro-os> ")!=NULL,"shell prompt after command");
}
static void install_module(const char *host,const char *guest){
    FILE *f=fopen(host,"rb");check(f!=NULL,"open test module");
    unsigned char bytes[100];unsigned n;bool first=true;
    while((n=fread(bytes,1,sizeof bytes,f))!=0){
        char cmd[320];unsigned off=(unsigned)snprintf(cmd,sizeof cmd,"%s %s ",first?"hexwrite":"hexappend",guest);
        for(unsigned j=0;j<n;j++)off+=(unsigned)snprintf(cmd+off,sizeof cmd-off,"%02x",bytes[j]);
        command(cmd,"wrote");first=false;
    }
    check(!ferror(f)&&!first,"read module");fclose(f);
}
/* Deliberate test double: tests the IPC and file bytes, not Python semantics. */
int mos_python_execute(const char *src,size_t len,const char *path,bool check_only,void (*write)(const char*,size_t)) {
    python_calls++;
    check(len==strlen(src),"source length matches");
    check(path[0]!=0,"source filename passed");
    if(check_only){check(!strcmp(path,"/apps/test.py"),"compile-only path");return 0;}
    if(!strcmp(src,"for i in range(3):\n    print(i)\nprint(42)\n")){write("0\n1\n2\n42\n",9);return 0;}
    if(!strcmp(src,"print(42)\n")){write("42\n",3);return 0;}
    if(!strcmp(src,"error")){write("synthetic error\n",16);return 1;}
    if(!strcmp(src,"spam")){for(unsigned i=0;i<4000;i++)write("x",1);return 0;}
    check(false,"unexpected test engine source");return 1;
}
static void direct_fs(const char *op,const char *path,const char *data){
    strcpy(fm.operation,op);strcpy(fm.path,path);strcpy(fm.data,data);
    ++fm.request_seq;current_pd=P_TERM;microkit_notify(1);pump();
}
static int stress(void){
    boot();char path[64];
    for(unsigned i=0;i<4091;i++){
        snprintf(path,sizeof path,"/d%04u",i);direct_fs("mkdir",path,"");check(strstr(fm.reply,"directory created")!=NULL,"4096 entries");
    }
    command("fsinfo","Free entries: 0");command("mkdir /overflow","filesystem full");
    command("ls /","... more: ls <path>");command("ls / 4095","d4090/");
    command("sync","Filesystem saved successfully");boot();command("cd /d4090","/d4090");
    command("rmdir /d4089","removed");command("touch /replacement","file created");
    puts("PASS: 4096 nodes, full-entry rejection, paged listing, reboot, entry reuse");
    memset(disk,0,sizeof disk);boot();command("rm /home/readme.txt","removed");command("rm /system/version.txt","removed");
    for(unsigned i=0;i<256;i++){
        snprintf(path,sizeof path,"/f%03u",i);fm.edit_length=16383;memset(fm.edit_text,'A'+(i%26),fm.edit_length);
        direct_fs("editwrite",path,"");check(!strcmp(fm.reply,"OK"),"fill entire arena");
    }
    command("fsinfo","arena allocated: 4194304 / 4194304");command("touch /overflow","filesystem full");
    command("rm /f001","removed");command("write /new reused","wrote 6 bytes");
    direct_fs("editread","/f255","");check(fm.edit_length==16383 && fm.edit_text[16382]=='V',"tail survives compaction");
    command("sync","Filesystem saved successfully");boot();direct_fs("editread","/f255","");check(fm.edit_length==16383 && fm.edit_text[16382]=='V',"max arena reboot");
    command("cat /new","reused");command("write /f000 short","wrote 5 bytes");
    command("cp /f255 /copy","copied");direct_fs("editread","/copy","");check(fm.edit_length==16383 && fm.edit_text[0]=='V',"copy after shrink");
    puts("PASS: 4 MiB data arena exhaustion, extent compaction, deletion reuse, large checkpoint, shrink and copy");return 0;
}
int main(int argc,char **argv)
{
    if(argc==2 && !strcmp(argv[1],"--stress"))return stress();
    if(argc==3 && !strcmp(argv[1],"--fresh")){
        FILE *f=fopen(argv[2],"rb");check(f!=NULL,"open prepared disk");
        check(fread(disk,1,sizeof(disk),f)==sizeof(disk),"read prepared disk");fclose(f);
        boot();command("fsinfo","No unsaved changes");
        command("cat /projects/hello.py","Hello from Micro Studio!");
        command("cat /projects/hello.c","int main(void)");
        command("write /projects/fresh-test.txt Ready","wrote 5 bytes");
        command("sync","Filesystem saved successfully");boot();
        command("cat /projects/fresh-test.txt","Ready");
        puts("PASS: freshly prepared host disk boots in production filesystem; source examples and checkpoint persistence");return 0;
    }
    if(argc==2){
        FILE *f=fopen(argv[1],"rb");check(f!=NULL,"open host disk");
        check(fread(disk,1,sizeof(disk),f)==sizeof(disk),"read host disk");fclose(f);
        boot();command("cat /apps/old.txt","hello");
        command("ls /apps/bin","raw.bin  (3842 bytes) [binary]");
        command("hexview /apps/bin/raw.bin","00 01 02 03 04 05 06 07");
        command("runfile /apps/sdk-demo.elf","[C test transport]");
        check(sdk_image(code_page),"large raw SDK ELF delivered");
        command("runfile /apps/sdk-globals.elf","[C test transport]");
        check(sdk2_image(code_page),"two-segment SDK ELF delivered");
        command("runfile /apps/sdk-files.elf","[C test transport]");
        check(sdk2_image(code_page),"SDK file-stream ELF delivered");
        command("nativeexec /apps/sdk-files.elf 42 < /apps/old.txt","[C test transport]");
        check(strstr(am.args," 42 /apps/old.txt")!=NULL,"stdin path passed through IPC");
        command("nativeexec /apps/sdk-files.elf < relative.txt","invalid input path");
        command("nativeexec /apps/sdk-demo.elf < /apps/old.txt","requires SDK v2 ELF");
        command("nativeexec /apps/sdk-files.elf","[C test transport]");
        check(strstr(am.args,"/apps/old.txt")==NULL,"stdin path cleared on later run");
        command("sync","Filesystem saved successfully");
        boot();command("cat /apps/old.txt","hello");
        puts("PASS: host migration/import disk readable by production C filesystem");return 0;
    }
    boot();
    command("fsinfo","UNSAVED changes");
    command("diskinfo","virtio-blk: available");
    command("mkdir projects","directory created");
    command("cd projects","/projects");
    command("write hello.txt Persisted across a reboot!","wrote 26 bytes");
    command("cat hello.txt","Persisted across a reboot!");
    /* Direct client call to FS load API; terminal is the sole FS client. */
    strcpy(fm.operation, "load");
    strcpy(fm.path, "hello.txt");
    ++fm.request_seq;
    current_pd=P_TERM; microkit_notify(1);
    pump();
    check(strstr(fm.reply, "OK:Persisted across a reboot!") != NULL,
          "machine-oriented program loading protocol");
    command("sync","Filesystem saved successfully (slot 0");
    command("fsinfo","No unsaved changes");
    check(disk[8192][0]=='M' && disk[8192][1]=='R',"slot A header committed");

    boot();
    command("cat /projects/hello.txt","Persisted across a reboot!");
    command("write /projects/hello.txt second snapshot","wrote 15 bytes");
    command("sync","Filesystem saved successfully (slot 1");
    boot();
    command("cat /projects/hello.txt","second snapshot");

    /* A payload corruption in the newest slot should fall back to slot A. */
    disk[8192+1+(44*4096+8+4*1024*1024+511)/512+1][100] ^= 0x7fu;
    boot();
    command("cat /projects/hello.txt","Persisted across a reboot!");
    command("diskinfo","Active slot 0");

    /* v0.8: exercising the long 216-character Base64 ELF write through the
     * actual UART parser -> filesystem -> snapshot -> reboot pathway. */
    command("mkdir /apps", "directory created");
    command("write /apps/square.elf f0VMRgIBAQAAAAAAAAAAAAMAtwABAAAAgAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAEAAOAABAAAAAAAAAAEAAAAFAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAoAAAAAAAAACgAAAAAAAAABAAAAAAAAAAAAAAAAAAAADoAIBSACAAG8ADX9YAAAAAAAAAAAAAAAAAAAAAAAAAAA==", "wrote 216 bytes");
    command("sync", "Filesystem saved successfully");
    boot();
    command("ls /apps", "square.elf");
    command("cat /apps/square.elf", "f0VMRgIBAQ");

    /* v1.0: longest supported ELF, 248 Base64 characters, passes through
     * actual UART input parser, MicroFS, disk checkpoints, and reboot. */
    command("write /apps/log.elf f0VMRgIBAQAAAAAAAAAAAAMAtwABAAAAiAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAEAAOAABAAAAAAAAAAEAAAAFAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAuAAAAAAAAAC4AAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAP17vqnzCwD5/QMAkfMDACogAD/W6ACAUmAiExvzC0D5/XvCqMADX9YAAAAAAAAAAA==", "wrote 248 bytes");
    command("sync", "Filesystem saved successfully");
    boot();
    command("ls /apps", "log.elf");
    command("cat /apps/log.elf", "f0VMRgIBAQ");

    command("write /apps/series.elf.0 f0VMRgIBAQAAAAAAAAAAAAMAtwABAAAAgAAAAAAAAABAAAAAAAAAAAAAAAAAAAAAAAAAAEAAOAABAAAAAAAAAAEAAAAFAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA5AAAAAAAAADkAAAAAAAAABAAAAAAAAAAAAAAAAAAAADgAgA06AMAKgl9gFIqAIBSH6EP8QkxiZrpAwnLS30KGyt4KrhKBQCRKwEKi38FAPFh//9U","wrote 240 bytes");
    command("write /apps/series.elf.1 QAEANB+hD/EKfYBS4AMfKikQAJEIMYqaKkVAuAgFAPFAAQALof//VCAAALnAA1/W","wrote 64 bytes");
    command("write /apps/series.elf MOS12 228 1946845732","wrote 20 bytes");
    command("sync","Filesystem saved successfully");
    boot();
    command("cat /apps/series.elf","MOS12 228 1946845732");
    command("ls /apps","series.elf.0");
    command("cat /apps/series.elf.1","QAEANB");
    command("hexwrite /apps/raw.bin 00017fff00","wrote 5 binary bytes");
    command("hexappend /apps/raw.bin 80ff","wrote 2 binary bytes");
    command("hexview /apps/raw.bin","00 01 7f ff 00 80 ff");
    command("cat /apps/raw.bin","binary file");
    command("sync","Filesystem saved successfully");
    boot();
    command("hexview /apps/raw.bin","00 01 7f ff 00 80 ff");
    command("stat /apps/raw.bin","size=7 bytes");
    command("open /apps/raw.bin r","fd=3");
    command("open /apps/raw.bin rw","fd=4");
    command("read 3 3","00 01 7f");
    command("read 3 4","ff 00 80 ff");
    command("read 3 1","read 0 bytes; offset=7");
    command("seek 3 1","offset=1");
    command("writefd 3 ff","read-only descriptor");
    command("seek 4 1","offset=1");
    command("writefd 4 aabb","wrote 2 bytes; offset=3");
    command("read 3 2","aa bb");
    command("rm /apps/raw.bin","file is open");
    command("close 3","closed");
    command("close 4","closed");
    command("read 3 1","invalid file descriptor");
    command("hexview /apps/raw.bin","00 aa bb ff 00 80 ff");
    command("seek 42949672960 0","invalid file descriptor");
    command("hexwrite /apps/raw.bin 00017fff0080ff","wrote 7 binary bytes");
    /* Actual editor -> FS transactions, cursor editing, loss prevention, persistence. */
    keys("edit /apps/main.c\r", "MICRO EDIT");
    keys("int main(void) {\r\n\treturn 4;\r}\r", "return 4;");
    keys("\x1b[A\x1b[A\x1b[F\x1b[D", "Col");
    keys("2", "return 42;");
    keys("\x18", "Unsaved edits");
    keys("\x13", "Saved to MicroFS RAM");
    keys("\x18", "micro-os> ");
    command("cat /apps/main.c", "return 42;");
    command("cp /apps/main.c /apps/copy.c", "copied");
    command("mv /apps/copy.c /apps/moved.c", "moved");
    command("cat /apps/moved.c", "return 42;");
    command("cp /apps/main.c /apps/moved.c", "destination already exists");
    command("mkdir /apps/sub", "directory created");
    command("mv /apps /apps/sub/loop", "cannot move directory into itself");
    command("cp /apps/raw.bin /apps/copy.bin", "copied");
    command("hexview /apps/copy.bin", "00 01 7f ff 00 80 ff");
    command("edit /apps/raw.bin", "not an ASCII text file");
    command("edit /missing/a.c", "missing parent");
    keys("edit /apps/main.c\r", "return 42;");
    keys("BAD", "BADint");
    keys("\x11", "discarded");
    command("cat /apps/main.c", "int main(void)");
    keys("edit /apps/long.py\r", "MICRO EDIT");
    char chunk[257];memset(chunk,'a',256);chunk[256]=0;
    for(unsigned i=0;i<63;i++)keys(chunk,NULL);
    keys(chunk,"Document full");
    keys("\x13","Saved to MicroFS RAM");
    keys("\x18","micro-os> ");
    command("ls /apps","long.py  (16383 bytes)");
    command("sync","Filesystem saved successfully");
    boot();
    keys("edit /apps/long.py\r","16383/16383 bytes");
    keys("\x18","micro-os> ");
    keys("edit /apps/main.c\r","return 42;");
    keys("\x12","Compilation successful");
    check(strstr(output,"[C test transport]")!=NULL,"editor C run path");
    command("cc /apps/main.c -o /apps/other.elf","Compilation successful");
    command("hexview /apps/other.elf","7f 45 4c 46");
    command("cc /apps/missing.c","source not found");
    command("sync","Filesystem saved successfully");
    boot();command("runfile /apps/other.elf","[C test transport]");
    keys("edit /apps/empty.txt\r","MICRO EDIT");
    keys("\x13","Saved to MicroFS RAM");
    keys("\x18","micro-os> ");
    command("ls /apps","empty.txt  (0 bytes)");
    keys("edit /apps/test.py\r","MICRO EDIT");
    keys("print(42)\r","print(42)");
    keys("\x12","42\r\n");
    check(strstr(output,"Program finished")!=NULL,"Python success reply");
    command("pycheck /apps/test.py","Syntax check passed");
    keys("edit /apps/indent.py\r","Indent: AUTO");
    keys("for i in range(3):\r","Col 5");
    keys("print(i)\r","Col 5");
    keys("\x17","....print(i)");
    keys("\x17","    print(i)");
    keys("\x04print(42)","print(42)");
    keys("\x13\x18","micro-os> "); /* queued exit survives save IPC */
    command("cat /apps/indent.py","for i in range(3):\r\n    print(i)\r\nprint(42)");
    keys("edit /apps/paste.py\r","Indent: AUTO");
    keys("\x1b[200~for i in range(3):\r\n    print(i)\r\nprint(42)\r\n\x1b[201~","print(i)");
    keys("\x12","Program finished");
    check(strstr(output,"0\r\n1\r\n2\r\n42")!=NULL,"exact pasted Python bytes delivered to engine");
    puts("PASS: auto-indent, raw/bracketed paste, dedent, visible spaces, queued save/exit, pycheck");
    keys("edit /apps/raw.py\r","Indent: AUTO");
    keys("\x14","Indent: RAW");
    keys("for i in range(3):\r    print(i)\rprint(42)\r","print(i)");
    keys("\x12","Program finished");
    command("sync","Filesystem saved successfully");
    boot();command("python /apps/test.py","42\r\n");
    command("runfile /apps/test.py","Program finished");
    unsigned calls=python_calls;
    command("python /apps/missing.py","source file not found");
    command("python /apps/raw.bin","not an ASCII text file");
    check(python_calls==calls,"bad paths did not reach runtime");
    command("write /apps/error.py error","wrote 5 bytes");
    command("python /apps/error.py","Program failed");
    command("write /apps/spam.py spam","wrote 4 bytes");
    command("python /apps/spam.py","output truncated");
    keys("edit /apps/link.c\r","MICRO EDIT");
    keys("#include <stdlib.h>\rint f(int x){return abs(x);}\rint main(void){int a[2]={-42,3};return f(a[0]);}\r","return f");
    keys("\x12","Compilation successful");
    check(sdk2_image(code_page),"in-guest linked ELF dispatched");
    command("sync","Filesystem saved successfully");boot();
    command("runfile /apps/link.elf","[C test transport]");
    check(sdk2_image(code_page),"in-guest linked ELF persisted");
    puts("PASS: Micro Edit -> MCC SDK linkage -> MicroFS -> runner -> reboot");
    command("mkdir /sdk-test", "directory created");
    sdk_fs_server_vaddr=(uintptr_t)&sdk_req;
    sdk_req=(mos_fs_request_t){.op=MOS_FS_OPEN,.flags=MOS_FS_CREATE|MOS_FS_WRITE|MOS_FS_TRUNC};
    strcpy(sdk_req.path,"/sdk-test/results.txt");
    check(protected(MOS_FS_SERVER_CHANNEL,0)==0 && !sdk_req.status,"sdk open");
    unsigned sh=sdk_req.result;
    sdk_req=(mos_fs_request_t){.op=MOS_FS_PUT,.handle=sh,.count=9};memcpy(sdk_req.data,"1\n4\n9\n16\n",9);
    check(protected(MOS_FS_SERVER_CHANNEL,0)==0 && !sdk_req.status && sdk_req.result==9,"sdk write");
    sdk_req=(mos_fs_request_t){.op=MOS_FS_CLOSE,.handle=sh};
    check(protected(MOS_FS_SERVER_CHANNEL,0)==0&&!sdk_req.status,"sdk close");
    command("cat /sdk-test/results.txt","1\r\n4\r\n9\r\n16");
    command("sync","Filesystem saved successfully");boot();
    command("cat /sdk-test/results.txt","1\r\n4\r\n9\r\n16");
    puts("PASS: SDK-created file visible to shell and persistent after simulated reboot");
    install_module("build/mld-main.o","/apps/mld-main.o");
    install_module("build/mld-math.o","/apps/mld-math.o");
    command("ld /apps/mld-main.o -o /apps/mld-bad.elf","undefined symbol");
    command("ld /apps/mld-main.o /apps/mld-math.o -o /apps/mld.elf","[LD] Linked:");
    command("runfile /apps/mld.elf","[C test transport]");
    command("sync","Filesystem saved successfully");boot();
    command("runfile /apps/mld.elf","[C test transport]");
    puts("PASS: shell -> object reads -> MLD -> ELF write -> runner -> checkpoint reboot");
    command("version","Micro-OS v2.0-preview");
    keys("studio\r","MICRO STUDIO");
    keys("8\r","Path (empty cancels)>");
    keys("/studio-test\r","directory created");
    keys("9\r","Path (empty cancels)>");
    keys("/\r","studio-test");
    keys("2\r","Path (empty cancels)>");
    keys("/studio-test/hello.py\r","MICRO EDIT");
    keys("print(42)\r\x13","Saved to MicroFS RAM");
    keys("\x18","studio>");
    keys("3\r","Path (empty cancels)>");
    keys("/studio-test/hello.py\r","Program finished");
    keys("0\r","micro-os>");
    command("cat /studio-test/hello.py","print(42)");
    puts("PASS: editor/FS/Python worker IPC, reboot, error and output cap (test engine substitute)");
    puts("PASS: editor multiline input, cursor editing, save/discard, full-size text, copy/move, reboot");
    check(block_ops >= 6u * 352u,"many independent sector transfers occurred");
    puts("PASS: filesystem/terminal IPC, disk commits, reboot restoration, and CRC fallback");
    return 0;
}
