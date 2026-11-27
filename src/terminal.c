/* Micro-OS v0.9: interactive shell with independent UART and filesystem PDs.
 * Filesystem commands are sent asynchronously through a shared mailbox.
 */
#include <stdint.h>
#include <stdbool.h>
#include <microkit.h>
#include "ring.h"
#include "fs_protocol.h"
#include "app_protocol.h"
#include "elf_loader.h"
#include "trusted_elf.h"
#include "app_utils.h"
#include "editor.h"
#include "python_protocol.h"
#include "mcc.h"
#include "mld.h"
#define CH_PYTHON 3
uintptr_t python_mailbox_vaddr=0;
static bool waiting_python_fs, waiting_python, python_check_only;
static char python_path[PY_PATH_CAP];
static uint32_t awaiting_python_seq;

#define CH_UART_DRIVER 0
#define CH_FILESYSTEM  1
#define CH_APPMANAGER  2
#define MAX_LINE       320u

/* Addresses patched by the Microkit image builder. */
uintptr_t rx_ring_vaddr = 0;
uintptr_t tx_ring_vaddr = 0;
uintptr_t fs_mailbox_vaddr = 0;
uintptr_t app_mailbox_vaddr = 0;
uintptr_t native_code_vaddr = 0;
uintptr_t trusted_code_vaddr = 0;
static uint8_t trusted_image[TRUSTED_ELF_MAX];
static char trusted_path[FS_PATH_LEN];
static char trusted_stdin[MOS_FS_PATH];
static unsigned trusted_size, trusted_received, trusted_chunk_index, trusted_input;
static uint32_t trusted_crc;
static bool waiting_trusted_fs;
static unsigned cc_pending; /* 1 source read, 2 output write */
static bool cc_run;
static char cc_output[FS_PATH_LEN];
static uint8_t cc_image[TRUSTED_ELF_MAX];
static uint8_t ld_bytes[MLD_MAX_OBJECTS][MLD_MAX_INPUT];
static mld_object_t ld_objects[MLD_MAX_OBJECTS];
static char ld_paths[MLD_MAX_OBJECTS][FS_PATH_LEN],ld_output[FS_PATH_LEN];
static unsigned ld_count,ld_index,ld_pending; /* 1 read, 2 write */

static char line[MAX_LINE];
static unsigned line_length = 0;
static bool last_was_cr = false;
static bool waiting_fs = false;
static bool waiting_app = false;
static bool waiting_exec_fs = false;
static bool waiting_native_fs = false;
static unsigned native_input = 0;
static uint32_t awaiting_sequence = 0;
static uint32_t awaiting_app_sequence = 0;
static editor_doc_t editor;
static bool editor_active, editor_redraw, editor_run_after_save;
static unsigned editor_escape, editor_csi;
static bool editor_autoindent, editor_paste, editor_show_spaces;
static uint32_t rx_dropped_seen;
static char editor_path[FS_PATH_LEN];
static char editor_status[100];
typedef enum { ED_IDLE, ED_OPEN, ED_SAVE } editor_request_t;
static editor_request_t editor_request;
static bool run_command(const char *cmd);

static void emit_char(char c)
{
    /* Output that exceeds the 32-KiB ring can be dropped in this prototype. */
    (void)ring_push((ring_t *)tx_ring_vaddr, (uint8_t)c);
}
static void emit(const char *s)
{
    while (*s != '\0') {
        if (*s == '\n') emit_char('\r');
        emit_char(*s++);
    }
}
static bool equals(const char *a, const char *b)
{
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}
static bool starts_with(const char *a, const char *prefix)
{
    while (*prefix) { if (*a++ != *prefix++) return false; }
    return true;
}
static void copy_bounded(char *out, unsigned cap, const char *src)
{
    unsigned i = 0;
    while (i + 1u < cap && src[i] != '\0') { out[i] = src[i]; ++i; }
    if (cap > 0) out[i] = '\0';
}
static unsigned string_len(const char *s)
{
    unsigned i = 0;
    while (s[i]) ++i;
    return i;
}
static bool studio_active;
static unsigned studio_path_mode;
static void prompt(void) {
    if(studio_path_mode)emit("Path (empty cancels)> ");
    else emit(studio_active?"studio> ":"micro-os> ");
}
static void studio_draw(void) {
    emit("\x1b[2J\x1b[H\x1b[36;1m");
    emit("+----------------------------------------------------------+\n");
    emit("| MICRO STUDIO  |  Micro-OS 2.0 preview                     |\n");
    emit("+----------------------------------------------------------+\n\x1b[0m");
    emit("  1  Browse workspace       2  Edit / create source\n");
    emit("  3  Run source or ELF      4  Storage status\n");
    emit("  5  System processes       6  Save filesystem\n");
    emit("  7  Browse applications    8  Create directory\n");
    emit("  9  Browse any directory   0  Return to shell\n");
    emit("------------------------------------------------------------\n");
    emit(" C / Python / MOS | Ctrl+R in editor to run | m = menu\n");
    emit(" Type a number, or enter an ordinary shell command.\n\n");
}
/* Menu input uses the exact same command dispatcher and IPC as the shell. */
static bool studio_input(const char *cmd){
    if(studio_path_mode){
        unsigned mode=studio_path_mode;studio_path_mode=0;
        if(!*cmd){emit("Cancelled.\n");return false;}
        if(string_len(cmd)>=FS_PATH_LEN){emit("Path too long.\n");return false;}
        for(unsigned i=0;cmd[i];i++)if(cmd[i]==' '){emit("Paths cannot contain spaces.\n");return false;}
        const char *prefix=mode==2?"edit ":mode==3?"runfile ":mode==8?"mkdir ":"ls ";
        char translated[FS_PATH_LEN+16];copy_bounded(translated,sizeof translated,prefix);
        unsigned n=string_len(translated);copy_bounded(translated+n,sizeof translated-n,cmd);
        return run_command(translated);
    }
    if(!studio_active)return run_command(cmd);
    if(equals(cmd,"m")){studio_draw();return false;}
    if(equals(cmd,"0")||equals(cmd,"shell")){studio_active=false;emit("Returned to shell.\n");return false;}
    if(equals(cmd,"1"))return run_command("ls /projects");
    if(equals(cmd,"4"))return run_command("fsinfo");
    if(equals(cmd,"5"))return run_command("ps");
    if(equals(cmd,"6"))return run_command("sync");
    if(equals(cmd,"7"))return run_command("ls /apps");
    if(equals(cmd,"2")||equals(cmd,"3")||equals(cmd,"8")||equals(cmd,"9")){
        studio_path_mode=(unsigned)(cmd[0]-'0');return false;
    }
    return run_command(cmd);
}

/* Split a command into operation, path, and optional free-form content.
 * Paths cannot contain spaces. The content of 'write'/'append' may contain spaces.
 */
static bool parse_fs_command(const char *input, char op[FS_OP_LEN],
                             char path[FS_PATH_LEN], char data[FS_REQUEST_LEN])
{
    unsigned idx = 0, n = 0;
    while (input[idx] == ' ') ++idx;
    while (input[idx] && input[idx] != ' ') {
        if (n + 1u >= FS_OP_LEN) return false;
        op[n++] = input[idx++];
    }
    op[n] = '\0';
    while (input[idx] == ' ') ++idx;
    n = 0;
    while (input[idx] && input[idx] != ' ') {
        if (n + 1u >= FS_PATH_LEN) return false;
        path[n++] = input[idx++];
    }
    path[n] = '\0';
    while (input[idx] == ' ') ++idx;
    if (string_len(input + idx) >= FS_REQUEST_LEN) return false;
    copy_bounded(data, FS_REQUEST_LEN, input + idx);
    return true;
}
static bool is_fs_op(const char *op)
{
    return equals(op,"open") || equals(op,"read") || equals(op,"seek") || equals(op,"writefd") || equals(op,"close") || equals(op,"stat") || equals(op, "ls") || equals(op, "pwd") || equals(op, "mkdir") ||
           equals(op, "touch") || equals(op, "cp") || equals(op, "mv") || equals(op, "cd") || equals(op, "cat") ||
           equals(op, "write") || equals(op, "append") || equals(op,"hexwrite") || equals(op,"hexappend") || equals(op,"hexview") || equals(op, "rm") ||
           equals(op, "rmdir") || equals(op, "fsinfo") ||
           equals(op, "diskinfo") || equals(op, "sync");
}
static bool start_fs_command(const char *input)
{
    char op[FS_OP_LEN], path[FS_PATH_LEN], data[FS_REQUEST_LEN];
    if (!parse_fs_command(input, op, path, data)) {
        emit("Command too long (try a shorter path or text).\n");
        return false;
    }
    if (!is_fs_op(op)) return false;
    bool takes_content = equals(op,"open") || equals(op,"read") || equals(op,"seek") || equals(op,"writefd") || equals(op, "cp") || equals(op,"mv") || equals(op, "write") || equals(op, "append") || equals(op,"hexwrite") || equals(op,"hexappend");
    bool needs_path = equals(op,"stat") || equals(op,"close") || equals(op, "touch") || equals(op, "mkdir") ||
                      equals(op, "cat") || equals(op,"hexview") || equals(op, "rm") ||
                      equals(op, "rmdir") || takes_content;
    if (needs_path && path[0] == '\0') {
        emit("Usage: "); emit(op); emit(" <path>");
        if (takes_content) emit(" <text>");
        emit("\n");
        return false;
    }
    if (takes_content && data[0] == '\0') {
        emit("Usage: "); emit(op); emit(" <path> <text>\n");
        return false;
    }
    if (!takes_content && !equals(op,"ls") && data[0] != '\0') {
        emit("Unexpected argument. Paths cannot contain spaces.\n");
        return false;
    }
    fs_mailbox_t *m = (fs_mailbox_t *)fs_mailbox_vaddr;
    copy_bounded(m->operation, FS_OP_LEN, op);
    copy_bounded(m->path, FS_PATH_LEN, path);
    copy_bounded(m->data, FS_REQUEST_LEN, data);
    awaiting_sequence = __atomic_load_n(&m->request_seq, __ATOMIC_RELAXED) + 1u;
    waiting_fs = true;
    __atomic_store_n(&m->request_seq, awaiting_sequence, __ATOMIC_RELEASE);
    microkit_notify(CH_FILESYSTEM);
    return true;
}

/* Editor owns the terminal while open. Redraw once per received input batch.
 * A 12x64 viewport keeps each redraw under the UART ring. */
#define ED_ROWS 12u
#define ED_COLS 64u
static void editor_message(const char *text)
{copy_bounded(editor_status,sizeof(editor_status),text);editor_redraw=true;}
static void editor_num(unsigned n)
{char b[16]="";append_u64(b,sizeof(b),n);emit(b);}
static void editor_draw(void)
{
    if(!editor_active || !editor_redraw)return;
    editor_redraw=false;
    unsigned row=ed_row(&editor),col=editor.cursor-ed_start(&editor,editor.cursor);
    if(row<editor.top)editor.top=row;
    if(row>=editor.top+ED_ROWS)editor.top=row-ED_ROWS+1;
    if(col<editor.left)editor.left=col;
    if(col>=editor.left+ED_COLS)editor.left=col-ED_COLS+1;
    emit("\x1b[2J\x1b[H\x1b[7m MICRO EDIT 2.0 | ");
    for(unsigned i=0;editor_path[i] && i<42;i++)emit_char(editor_path[i]);
    emit(editor.dirty?" * ":"   ");emit("\x1b[0m\n");
    unsigned pos=0,r=0;
    while(r<editor.top && pos<editor.len){if(editor.text[pos++]=='\n')++r;}
    bool have_line=true;
    for(unsigned j=0;j<ED_ROWS;j++){
        if(have_line){
            unsigned number=editor.top+j+1;
            if(number<1000)emit_char(' ');
            if(number<100)emit_char(' ');
            if(number<10)emit_char(' ');
            editor_num(number);emit(" | ");
            unsigned end=ed_end(&editor,pos);
            unsigned leading=0;
            while(pos+leading<end && (editor.text[pos+leading]==' ' || editor.text[pos+leading]=='\t'))++leading;
            for(unsigned k=editor.left;k<end-pos && k<editor.left+ED_COLS;k++){
                char c=editor.text[pos+k];
                if(editor_show_spaces && k<leading)emit_char(c=='\t'?'>':'.');
                else emit_char(c=='\t'?' ':c);
            }
            if(end==editor.len)have_line=false;else pos=end+1;
        }else emit("   ~ |");
        emit("\n");
    }
    emit("Ln ");editor_num(row+1);emit(" Col ");editor_num(col+1);emit(" | ");editor_num(editor.len);emit("/");editor_num(FS_EDIT_CAP-1u);emit(" bytes\n");
    emit("Ctrl+S Save  Ctrl+R Run  Ctrl+X Exit  Ctrl+Q Discard\n");
    emit(editor_autoindent?"Indent: AUTO":"Indent: RAW");
    emit(" | Ctrl+T Toggle | Ctrl+D Dedent | Ctrl+W Spaces\n");
    for(unsigned i=0;editor_status[i] && i<72;i++){
        unsigned char c=(unsigned char)editor_status[i];if(c>=32 && c<=126)emit_char((char)c);
    }
    emit("\x1b[");editor_num(row-editor.top+2);emit(";");editor_num(col-editor.left+8);emit("H");
}
static void editor_submit(const char *op)
{
    fs_mailbox_t *m=(fs_mailbox_t*)fs_mailbox_vaddr;
    copy_bounded(m->operation,FS_OP_LEN,op);
    copy_bounded(m->path,FS_PATH_LEN,editor_path);
    m->data[0]=0;
    if(editor_request==ED_SAVE){
        m->edit_length=editor.len;
        for(unsigned i=0;i<editor.len;i++)m->edit_text[i]=editor.text[i];
        m->edit_text[editor.len]=0;
    }
    awaiting_sequence=__atomic_load_n(&m->request_seq,__ATOMIC_RELAXED)+1u;
    waiting_fs=true;
    __atomic_store_n(&m->request_seq,awaiting_sequence,__ATOMIC_RELEASE);
    microkit_notify(CH_FILESYSTEM);
}
static bool editor_open(const char *path)
{
    if(!path[0] || string_len(path)>=FS_PATH_LEN){emit("Usage: edit <path>\n");return false;}
    for(unsigned i=0;path[i];i++)if(path[i]==' '){emit("Paths cannot contain spaces.\n");return false;}
    copy_bounded(editor_path,sizeof(editor_path),path);
    editor_request=ED_OPEN;editor_submit("editread");return true;
}
static void editor_close(void)
{
    editor_active=false;editor_redraw=false;editor_escape=0;editor_paste=false;
    emit("\x1b[?2004l\x1b[?1049l\n");
}
static bool suffix(const char *path,const char *ext)
{unsigned a=string_len(path),b=string_len(ext);return a>=b && equals(path+a-b,ext);}
static const char *language_command(const char *path)
{
    if(suffix(path,".mos"))return "exec ";
    if(suffix(path,".py"))return "python ";
    if(suffix(path,".c"))return "crun ";
    if(suffix(path,".elf"))return "nativeexec ";
    return 0;
}
static void editor_save(bool run)
{
    if(run && !suffix(editor_path,".mos") && !suffix(editor_path,".py") && !suffix(editor_path,".c")){
        editor_message("Run supports .mos, .py and C subset; Java pending.");return;
    }
    if(run && suffix(editor_path,".mos") && (editor.len==0 || editor.len>255)){
        editor_message(".mos runtime accepts 1..255 bytes. Save source separately.");return;
    }
    editor_run_after_save=run;editor_request=ED_SAVE;
    editor_submit("editwrite");
}
static void editor_key(uint8_t ch)
{
    if(editor_escape){
        if(editor_escape==1){editor_escape=(ch=='[' || ch=='O')?2:0;editor_csi=0;return;}
        if(ch>='0' && ch<='9'){
            if(editor_csi<10000u)editor_csi=editor_csi*10u+(unsigned)(ch-'0');
            return;
        }
        if(ch==';'){editor_escape=3;return;}
        unsigned param=editor_csi,state=editor_escape;
        editor_escape=0;editor_csi=0;
        if(state==2 && ch=='~' && param==200){editor_paste=true;return;}
        if(state==2 && ch=='~' && param==201){editor_paste=false;editor_redraw=true;return;}
        if(editor_paste)return;
        if(state!=2)return;
        if(ch=='A')ed_vertical(&editor,false);
        else if(ch=='B')ed_vertical(&editor,true);
        else if(ch=='C' && editor.cursor<editor.len)++editor.cursor;
        else if(ch=='D' && editor.cursor)--editor.cursor;
        else if(ch=='H' || (ch=='~' && (param==1 || param==7)))editor.cursor=ed_start(&editor,editor.cursor);
        else if(ch=='F' || (ch=='~' && (param==4 || param==8)))editor.cursor=ed_end(&editor,editor.cursor);
        else if(ch=='~' && param==3)ed_delete(&editor);
        else if(ch=='Z')ed_dedent(&editor);
        editor_redraw=true;return;
    }
    if(ch==27){editor_escape=1;return;}
    if(editor_paste){
        if(ch==3){editor_paste=false;editor_message("Paste cancelled; review inserted text.");return;}
        /* Bracketed paste bypasses auto-indent and editor shortcuts. */
        if(ch=='\r' || ch=='\n') {if(!ed_insert(&editor,'\n'))editor_message("Document full; paste truncated.");}
        else if(ch=='\t' || (ch>=32 && ch<=126)){if(!ed_insert(&editor,(char)ch))editor_message("Document full; paste truncated.");}
        editor_redraw=true;return;
    }
    if(ch==23){editor_show_spaces=!editor_show_spaces;editor_redraw=true;return;}
    if(ch==20){editor_autoindent=!editor_autoindent;editor_message(editor_autoindent?"Auto-indent enabled.":"Raw input: paste indentation exactly.");return;}
    if(ch==4){ed_dedent(&editor);editor_redraw=true;return;}
    if(ch==19){editor_save(false);return;}
    if(ch==18){editor_save(true);return;}
    if(ch==24){if(editor.dirty){editor_message("Unsaved edits: Ctrl+S to save or Ctrl+Q to discard.");return;}editor_close();prompt();return;}
    if(ch==17){editor_close();emit("Editor buffer discarded.\n");prompt();return;}
    if(ch==8 || ch==127){ed_backspace(&editor,editor_autoindent);}
    else if(ch=='\r' || ch=='\n'){if(!ed_newline(&editor,editor_autoindent,suffix(editor_path,".py")))editor_message("Document full.");}
    else if(ch=='\t'){
        unsigned spaces=4-(editor.cursor-ed_start(&editor,editor.cursor))%4;
        if(editor.len+spaces>=FS_EDIT_CAP)editor_message("Document full.");
        else while(spaces--)ed_insert(&editor,' ');
    }else if(ch>=32 && ch<=126){if(!ed_insert(&editor,(char)ch))editor_message("Document full.");}
    else return;
    editor_redraw=true;
}
/* Return true when an editor reply has been fully handled. */
static bool editor_reply(fs_mailbox_t *m)
{
    if(editor_request==ED_IDLE)return false;
    editor_request_t request=editor_request;editor_request=ED_IDLE;
    if(request==ED_OPEN){
        if((equals(m->reply,"OK") || equals(m->reply,"NEW")) && m->edit_length<FS_EDIT_CAP){
            ed_open(&editor,m->edit_text,m->edit_length,equals(m->reply,"NEW"));
            editor_active=true;editor_escape=0;editor_paste=false;
            editor_autoindent=suffix(editor_path,".py");editor_show_spaces=false;
            emit("\x1b[?1049h\x1b[?2004h");
            editor_message("Ctrl+T toggles auto-indent; save to RAM, sync to disk.");
            editor_draw();
        }else{emit("edit: ");emit(starts_with(m->reply,"ERR:")?m->reply+4:"invalid response\n");prompt();}
    }else if(equals(m->reply,"OK")){
        editor.dirty=false;
        if(editor_run_after_save){
            char cmd[FS_PATH_LEN+16];copy_bounded(cmd,sizeof(cmd),language_command(editor_path));str_append(cmd,sizeof(cmd),editor_path);
            editor_close();emit("Saved to MicroFS RAM; use sync for persistence.\n");
            if(!run_command(cmd))prompt();
        }else{editor_message("Saved to MicroFS RAM. Exit and sync to persist.");editor_draw();}
    }else{editor_message(starts_with(m->reply,"ERR:")?m->reply+4:"Save failed; buffer retained.");editor_draw();}
    editor_run_after_save=false;
    return true;
}

/* Submit one application request; manager performs dispatch in its own PD. */
static bool start_app_command(const char *operation, const char *arguments)
{
    if (string_len(arguments) >= APP_ARGS_CAP) {
        emit("Application command too long.\n");
        return false;
    }
    app_mailbox_t *m = (app_mailbox_t *)app_mailbox_vaddr;
    copy_bounded(m->operation, APP_OP_CAP, operation);
    copy_bounded(m->args, APP_ARGS_CAP, arguments);
    awaiting_app_sequence = __atomic_load_n(&m->request_seq, __ATOMIC_RELAXED) + 1u;
    waiting_app = true;
    __atomic_store_n(&m->request_seq, awaiting_app_sequence, __ATOMIC_RELEASE);
    microkit_notify(CH_APPMANAGER);
    return true;
}
/* File bundle: manifest "MOS12 <size> <crc32-decimal>" and numbered chunks. */
static void trusted_load(const char *path){
    fs_mailbox_t *m=(fs_mailbox_t*)fs_mailbox_vaddr;
    copy_bounded(m->operation,FS_OP_LEN,"load");
    copy_bounded(m->path,FS_PATH_LEN,path); m->data[0]=0;
    awaiting_sequence=__atomic_load_n(&m->request_seq,__ATOMIC_RELAXED)+1u;
    waiting_fs=waiting_trusted_fs=true;
    __atomic_store_n(&m->request_seq,awaiting_sequence,__ATOMIC_RELEASE);
    microkit_notify(CH_FILESYSTEM);
}
static bool decimal_u32(const char **p,uint32_t *out){
    uint32_t v=0; unsigned digits=0;
    while(**p>='0' && **p<='9'){
        unsigned d=(unsigned)(**p-'0');
        if(v>(UINT32_MAX-d)/10u)return false;
        v=v*10u+d; ++*p; ++digits;
    }
    if(!digits)return false;
    *out=v;return true;
}
static void trusted_next_chunk(void){
    char path[FS_PATH_LEN];
    copy_bounded(path,sizeof(path),trusted_path);
    str_append(path,sizeof(path),"."); append_u64(path,sizeof(path),trusted_chunk_index);
    trusted_load(path);
}
static bool start_trusted(const char *arg){
    unsigned n=0; while(arg[n] && arg[n]!=' ')++n;
    if(n==0 || n>=FS_PATH_LEN-4u){emit("Usage: nativeexec <ELF-or-manifest> [0..10000] [< /input]\n");return false;}
    for(unsigned i=0;i<n;i++)trusted_path[i]=arg[i];
    trusted_path[n]=0;
    const char *p=arg+n; uint32_t x=0;
    trusted_stdin[0]=0;
    while(*p==' ')p++;
    if(*p && *p!='<'){
        if(!decimal_u32(&p,&x)||x>10000||(*p&&*p!=' ')){emit("nativeexec: invalid argument\n");return false;}
        while(*p==' ')p++;
    }
    if(*p){
        if(*p++!='<'){emit("nativeexec: expected < /absolute/input/path\n");return false;}
        while(*p==' ')p++;
        unsigned k=0;while(p[k]&&p[k]!=' ')k++;
        if(!k||k>=sizeof trusted_stdin||p[0]!='/'){emit("nativeexec: invalid input path\n");return false;}
        for(unsigned j=0;j<k;j++)trusted_stdin[j]=p[j];
        trusted_stdin[k]=0;
        p+=k;while(*p==' ')p++;
        if(*p){emit("nativeexec: unexpected input suffix\n");return false;}
    }
    trusted_input=x;trusted_size=trusted_received=trusted_chunk_index=0;
    trusted_load(trusted_path); return true;
}
/* True if another asynchronous operation was dispatched. */
static bool trusted_reply(const char *reply){
    waiting_trusted_fs=false;
    if((starts_with(reply,"BIN:") || starts_with(reply,"BIG:")) && !trusted_size){
        fs_mailbox_t *m=(fs_mailbox_t*)fs_mailbox_vaddr;
        trusted_size=m->binary_length;
        bool big=starts_with(reply,"BIG:");
        if(trusted_size>TRUSTED_ELF_MAX || (!big && trusted_size>FS_REPLY_LEN-4u) || (big && trusted_size>=FS_EDIT_CAP)){emit("nativeexec: binary too large\n");return false;}
        for(unsigned i=0;i<trusted_size;i++)trusted_image[i]=(uint8_t)(big?m->edit_text[i]:reply[4+i]);
        goto validate_image;
    }
    if(!starts_with(reply,"OK:")){emit(starts_with(reply,"ERR:")?reply+4:"nativeexec: filesystem error\n");return false;}
    const char *p=reply+3;
    if(!trusted_size){
        uint32_t n,crc;
        if(!starts_with(p,"MOS12 ")){emit("nativeexec: invalid manifest\n");return false;}
        p+=6;
        if(!decimal_u32(&p,&n)||*p++!=' '||!decimal_u32(&p,&crc)||*p||n<132||n>TRUSTED_LEGACY_MAX){emit("nativeexec: invalid manifest\n");return false;}
        trusted_size=n;trusted_crc=crc;trusted_next_chunk();return true;
    }
    unsigned count=trusted_size-trusted_received;
    if(count>TRUSTED_CHUNK)count=TRUSTED_CHUNK;
    if(!trusted_chunk_decode(p,trusted_image+trusted_received,count)){emit("nativeexec: malformed chunk\n");return false;}
    trusted_received+=count; ++trusted_chunk_index;
    if(trusted_received<trusted_size){trusted_next_chunk();return true;}
    if(trusted_crc32(trusted_image,trusted_size)!=trusted_crc){emit("nativeexec: checksum mismatch\n");return false;}
validate_image:
    if(!trusted_elf_valid(trusted_image,trusted_size)){emit("nativeexec: unsupported ELF layout\n");return false;}
    if(trusted_stdin[0]&&!sdk2_image(trusted_image)){emit("nativeexec: input redirection requires SDK v2 ELF\n");return false;}
    uint8_t *out=(uint8_t*)trusted_code_vaddr;
    for(unsigned i=0;i<TRUSTED_CODE_MAP_SIZE;i++)out[i]=i<trusted_size?trusted_image[i]:0;
#ifdef __aarch64__
    for(uintptr_t a=trusted_code_vaddr;a<trusted_code_vaddr+TRUSTED_CODE_MAP_SIZE;a+=64u) __asm__ volatile("dc cvau, %0"::"r"(a):"memory");
    __asm__ volatile("dsb ish":::"memory");
#endif
    char args[APP_ARGS_CAP]=""; append_u64(args,sizeof(args),trusted_size);str_append(args,sizeof(args)," ");append_u64(args,sizeof(args),trusted_input);
    if(trusted_stdin[0]){str_append(args,sizeof(args)," ");str_append(args,sizeof(args),trusted_stdin);}
    return start_app_command("nativeexec",args);
}
static bool start_cc(const char *arg,bool run){
    char path[FS_PATH_LEN];unsigned n=0;while(arg[n]&&arg[n]!=' ')n++;
    if(!n||n>=FS_PATH_LEN-4){emit("Usage: cc <file.c> [-o <file.elf>] | crun <file.c>\n");return false;}
    for(unsigned i=0;i<n;i++)path[i]=arg[i];
    path[n]=0;
    if(!suffix(path,".c")){emit("cc: expected .c source\n");return false;}
    const char *rest=arg+n;while(*rest==' ')rest++;
    if(*rest){if(run||!starts_with(rest,"-o ")){emit("cc: expected -o <file.elf>\n");return false;}rest+=3;while(*rest==' ')rest++;if(!*rest||string_len(rest)>=FS_PATH_LEN||!suffix(rest,".elf")){emit("cc: output must end in .elf\n");return false;}for(unsigned i=0;rest[i];i++)if(rest[i]==' '){emit("cc: spaces in paths unsupported\n");return false;}copy_bounded(cc_output,sizeof(cc_output),rest);}
    else {copy_bounded(cc_output,sizeof(cc_output),path);cc_output[n-2]=0;str_append(cc_output,sizeof(cc_output),".elf");}
    fs_mailbox_t *m=(fs_mailbox_t*)fs_mailbox_vaddr;
    copy_bounded(m->operation,FS_OP_LEN,"editread");copy_bounded(m->path,FS_PATH_LEN,path);m->data[0]=0;
    cc_pending=1;cc_run=run;waiting_fs=true;awaiting_sequence=__atomic_load_n(&m->request_seq,__ATOMIC_RELAXED)+1u;__atomic_store_n(&m->request_seq,awaiting_sequence,__ATOMIC_RELEASE);microkit_notify(CH_FILESYSTEM);return true;
}
static bool cc_reply(fs_mailbox_t *m){
    unsigned phase=cc_pending;cc_pending=0;
    if(!equals(m->reply,"OK")){emit(starts_with(m->reply,"ERR:")?m->reply+4:"cc: source not found\n");return false;}
    if(phase==1){
        char error[128];if(m->edit_length>=FS_EDIT_CAP||m->edit_text[m->edit_length]!=0){emit("cc: invalid source\n");return false;}
        unsigned size=mcc_compile_auto(m->edit_text,cc_image,error,sizeof(error));
        if(!size){emit(error);return false;}
        copy_bounded(m->operation,FS_OP_LEN,"binarywrite");copy_bounded(m->path,FS_PATH_LEN,cc_output);m->data[0]=0;m->edit_length=size;for(unsigned i=0;i<size;i++)m->edit_text[i]=(char)cc_image[i];
        cc_pending=2;waiting_fs=true;awaiting_sequence=__atomic_load_n(&m->request_seq,__ATOMIC_RELAXED)+1u;__atomic_store_n(&m->request_seq,awaiting_sequence,__ATOMIC_RELEASE);microkit_notify(CH_FILESYSTEM);return true;
    }
    emit("[C] Compilation successful: ");emit(cc_output);emit(" (native AArch64 ELF; sync to persist)\n");
    if(cc_run)return start_trusted(cc_output);
    return false;
}
/* MLD reads genuine binary object files through the existing asynchronous FS interface. */
static void ld_request(const char *op,const char *path,unsigned phase){
    fs_mailbox_t *m=(fs_mailbox_t*)fs_mailbox_vaddr;
    copy_bounded(m->operation,FS_OP_LEN,op);copy_bounded(m->path,FS_PATH_LEN,path);m->data[0]=0;
    ld_pending=phase;waiting_fs=true;
    awaiting_sequence=__atomic_load_n(&m->request_seq,__ATOMIC_RELAXED)+1u;
    __atomic_store_n(&m->request_seq,awaiting_sequence,__ATOMIC_RELEASE);microkit_notify(CH_FILESYSTEM);
}
static bool start_ld(const char *p){
    ld_count=ld_index=0;ld_output[0]=0;
    while(*p){
        while(*p==' ')p++;
        if(!*p)break;
        char token[FS_PATH_LEN];unsigned n=0;
        while(*p&&*p!=' '){if(n+1>=sizeof token)goto usage;token[n++]=*p++;}token[n]=0;
        if(equals(token,"-o")){
            while(*p==' ')p++;
            n=0;while(*p&&*p!=' '){if(n+1>=sizeof ld_output)goto usage;ld_output[n++]=*p++;}ld_output[n]=0;
            while(*p==' ')p++;
            if(*p||!suffix(ld_output,".elf")||!ld_count)goto usage;
            ld_request("load",ld_paths[0],1);return true;
        }
        if(ld_count>=MLD_MAX_OBJECTS||!suffix(token,".o"))goto usage;
        copy_bounded(ld_paths[ld_count++],FS_PATH_LEN,token);
    }
usage:
    emit("Usage: ld <1..4 binary .o files> -o <file.elf>\n");return false;
}
static bool ld_reply(fs_mailbox_t *m){
    unsigned phase=ld_pending;ld_pending=0;
    if(phase==2){
        if(equals(m->reply,"OK")){emit("[LD] Linked: ");emit(ld_output);emit(" (native AArch64 ELF; sync to persist)\n");}
        else emit(starts_with(m->reply,"ERR:")?m->reply+4:"ld: output write failed\n");
        return false;
    }
    bool big=starts_with(m->reply,"BIG:"),small=starts_with(m->reply,"BIN:");
    unsigned n=m->binary_length;
    if((!big&&!small)||n>MLD_MAX_INPUT||(!big&&n>FS_REPLY_LEN-4)||n<64){emit("ld: expected a binary AArch64 object: ");emit(ld_paths[ld_index]);emit("\n");return false;}
    for(unsigned i=0;i<n;i++)ld_bytes[ld_index][i]=(uint8_t)(big?m->edit_text[i]:m->reply[i+4]);
    ld_objects[ld_index]=(mld_object_t){ld_bytes[ld_index],n};
    if(++ld_index<ld_count){ld_request("load",ld_paths[ld_index],1);return true;}
    char error[128];unsigned size=mld_link(ld_objects,ld_count,cc_image,error,sizeof error);
    if(!size){emit(error);return false;}
    m->edit_length=size;for(unsigned i=0;i<size;i++)m->edit_text[i]=(char)cc_image[i];
    ld_request("binarywrite",ld_output,2);return true;
}
/* Returns true if we have an outstanding filesystem request. */
static bool run_command(const char *cmd)
{
    if (equals(cmd, "")) {
        return false;
    } else if (equals(cmd,"help files")) {
        emit("File handles (8, numbers 3..10):\n  stat <path>\n  open <path> r|rw\n  read <fd> <0..256>   Hex bytes\n  seek <fd> <offset>   Absolute byte offset\n  writefd <fd> <hex>   Write bytes, mark binary\n  close <fd>\n  sync                Persist changes\n");
    } else if (equals(cmd, "help")) {
        emit("Commands:\n");
        emit("  help, about, version, studio, echo <text>, clear, devices, ipc\n");
        emit("  apps                List available isolated applications\n");
        emit("  run calc 7 + 5      Execute isolated calculator PD\n");
        emit("  run counter 8       Execute isolated counter PD\n");
        emit("  ps                  List static PDs and app job counts\n");
        emit("  exec <path>         Interpret .mos text from disk\n");
        emit("  elfrun <path> [n]   Run restricted AArch64 ELF; multi.elf logs DEC/HEX (decimal/hex)\n");
        emit("  nativeexec <ELF> [n] [< /input]  Run trusted C ELF\n");
        emit("  edit <path>         Open multiline Micro Edit\n");
        emit("  python <path>       Execute Python source\n");
        emit("  ld <1..4 .o files> -o <file.elf>  Link native modules with selected SDK exports\n");
        emit("  cc <file.c> [-o <file.elf>]  Compile C subset (SDK headers enable linked library)\n  crun <file.c>       Compile and execute\n");
        emit("  pycheck <path>      Compile Python without executing\n");
        emit("  runfile <path>      Run .mos, .py, .c or trusted .elf\n");
        emit("  cp/mv <src> <dst>   Copy file / move or rename\n");
        emit("  pwd                 Show current directory\n");
        emit("  ls [path] [index]   List files and folders (paged)\n");
        emit("  cd [path]           Change directory (default /)\n");
        emit("  mkdir <path>        Create a directory\n");
        emit("  touch <path>        Create an empty file\n");
        emit("  write <path> <text> Create/overwrite a text file\n");
        emit("  append <path> <text> Append text to a file\n");
        emit("  hexwrite/hexappend <path> <hex>  Write raw bytes\n");
        emit("  hexview <path>      View first 256 bytes as hex\n");
        emit("  cat <path>          Display a text file\n");
        emit("  rm <path>           Delete a file\n");
        emit("  rmdir <path>        Delete an empty directory\n");
        emit("  fsinfo              Filesystem statistics + unsaved status\n");
        emit("  diskinfo            VirtIO block disk and checkpoint info\n");
        emit("  sync                Save files and directories to disk\n");
        emit("More: help files (file descriptors).\n");
    } else if (equals(cmd, "about")) {
        emit("Micro-OS: C / seL4 Microkit, isolated protection domains.\n");
        emit("Drivers, shell, FS, console, manager, apps and VM use IPC.\n");
    } else if (equals(cmd,"studio")) {
        studio_active=true;studio_path_mode=0;studio_draw();
    } else if (equals(cmd, "version")) {
        emit("Micro-OS v2.0-preview / seL4 + Microkit 2.4.0 / AArch64 QEMU\n");
    } else if (equals(cmd,"edit")) {
        emit("Usage: edit <path>\n");
    } else if (starts_with(cmd,"edit ")) {
        return editor_open(cmd+5);
    } else if (starts_with(cmd,"ld ")) {
        return start_ld(cmd+3);
    } else if (starts_with(cmd,"cc ") || starts_with(cmd,"crun ")) {
        bool run=starts_with(cmd,"crun ");return start_cc(cmd+(run?5:3),run);
    } else if (starts_with(cmd,"runfile ")) {
        const char *path=cmd+8;
        const char *prefix=language_command(path);
        if(!prefix){emit("runfile: language not supported yet (.mos, .py, .c or trusted .elf only)\n");return false;}
        if(string_len(path)>=FS_PATH_LEN){emit("runfile: path too long\n");return false;}
        char translated[FS_PATH_LEN+16];copy_bounded(translated,sizeof(translated),prefix);str_append(translated,sizeof(translated),path);
        return run_command(translated);
    } else if (equals(cmd,"python")) {
        emit("Usage: python <source.py> (MicroPython batch mode)\n");
    } else if (starts_with(cmd,"python ") || starts_with(cmd,"pycheck ")) {
        bool check_only=starts_with(cmd,"pycheck ");
        const char *path=cmd+(check_only?8:7);
        if(!python_mailbox_vaddr){emit("Python runtime unavailable in this build.\n");return false;}
        if(!path[0] || string_len(path)>=FS_PATH_LEN){emit("Usage: python <source.py>\n");return false;}
        for(unsigned i=0;path[i];i++)if(path[i]==' '){emit("python: paths cannot contain spaces\n");return false;}
        fs_mailbox_t *m=(fs_mailbox_t*)fs_mailbox_vaddr;
        copy_bounded(m->operation,FS_OP_LEN,"editread");
        copy_bounded(m->path,FS_PATH_LEN,path);m->data[0]=0;
        awaiting_sequence=__atomic_load_n(&m->request_seq,__ATOMIC_RELAXED)+1u;
        waiting_fs=true;waiting_python_fs=true;
        python_check_only=check_only;copy_bounded(python_path,sizeof(python_path),path);
        __atomic_store_n(&m->request_seq,awaiting_sequence,__ATOMIC_RELEASE);
        microkit_notify(CH_FILESYSTEM);return true;
    } else if (equals(cmd, "apps")) {
        return start_app_command("apps", "");
    } else if (starts_with(cmd, "nativeexec ")) {
        return start_trusted(cmd+11);
    } else if (starts_with(cmd, "elfrun ") || starts_with(cmd, "exec ")) {
        bool native = starts_with(cmd, "elfrun ");
        const char *path = cmd + (native ? 7 : 5);
        char fs_path[FS_PATH_LEN];
        unsigned length = 0;
        while (path[length] != '\0' && path[length] != ' ') ++length;
        if (length == 0u || length >= FS_PATH_LEN) {
            emit("Usage: exec <path> | elfrun <path> [0..10000]\n"); return false;
        }
        for (unsigned j=0;j<length;++j) fs_path[j]=path[j];
        fs_path[length]='\0';
        native_input = 0;
        if (path[length] != '\0') {
            if (!native || path[length] != ' ') {
                emit("exec: extra arguments not supported\n"); return false;
            }
            const char *p = path + length + 1u;
            if (*p == '\0') { emit("elfrun: expected numeric argument\n"); return false; }
            unsigned x=0;
            while (*p >= '0' && *p <= '9') {
                x=x*10u+(unsigned)(*p++-'0');
                if (x>10000u) { emit("elfrun: argument must be 0..10000\n"); return false; }
            }
            if (*p != '\0') { emit("elfrun: invalid argument\n"); return false; }
            native_input=x;
        }
        fs_mailbox_t *m = (fs_mailbox_t *)fs_mailbox_vaddr;
        copy_bounded(m->operation, FS_OP_LEN, "load");
        copy_bounded(m->path, FS_PATH_LEN, fs_path);
        m->data[0] = '\0';
        awaiting_sequence = __atomic_load_n(&m->request_seq, __ATOMIC_RELAXED) + 1u;
        waiting_fs = true;
        waiting_exec_fs = !native;
        waiting_native_fs = native;
        __atomic_store_n(&m->request_seq, awaiting_sequence, __ATOMIC_RELEASE);
        microkit_notify(CH_FILESYSTEM);
        return true;
    } else if (equals(cmd, "elfrun")) {
        emit("Usage: elfrun /apps/square.elf 9\n");
    } else if (equals(cmd, "exec")) {
        emit("Usage: exec /apps/demo.mos\n");
    } else if (equals(cmd, "ps")) {
        return start_app_command("ps", "");
    } else if (starts_with(cmd, "run ")) {
        return start_app_command("run", cmd + 4);
    } else if (equals(cmd, "run")) {
        emit("Usage: run calc <a> <op> <b> | run counter <1..30>\n");
    } else if (equals(cmd, "echo")) {
        emit("\n");
    } else if (starts_with(cmd, "echo ")) {
        emit(cmd + 5); emit("\n");
    } else if (equals(cmd, "clear")) {
        emit("\x1b[2J\x1b[H");
    } else if (equals(cmd, "devices")) {
        emit("uart0: ARM PL011 serial device, IRQ 33 (UART driver PD)\n");
        emit("microfs: filesystem service; persistent after sync\n");
        emit("virtio-blk0: VirtIO MMIO block device (block driver PD, IRQ 79)\n");
    } else if (equals(cmd, "ipc")) {
        emit("Terminal <-> UART: separate shared RX/TX rings and notifications.\n");
        emit("Terminal <-> filesystem: shared request/reply mailbox + notifications.\n");
        emit("Filesystem <-> block driver: shared sector mailbox + notifications.\n");
        emit("UART and VirtIO drivers alone map their respective device MMIO.\n");
        emit("Terminal <-> app manager: mailbox + notifications.\n");
        emit("App manager <-> each isolated app: separate mailbox + notifications.\n");
        emit("Native runner -> console_service: queued DEC/HEX requests (no UART MMIO).\n");
    } else {
        char op[FS_OP_LEN], path[FS_PATH_LEN], data[FS_REQUEST_LEN];
        if (parse_fs_command(cmd, op, path, data) && is_fs_op(op)) {
            return start_fs_command(cmd);
        }
        emit("Unknown command: "); emit(cmd);
        emit("\nType 'help' for available commands.\n");
    }
    return false;
}
static void handle_input(uint8_t ch)
{
    /* CRLF normalization applies to both typed and pasted lines. */
    if (ch == '\n' && last_was_cr) { last_was_cr = false; return; }
    last_was_cr = (ch == '\r');
    if (waiting_fs || waiting_app || waiting_python) return;
    if (editor_active) {editor_key(ch);return;}
    if (ch == '\r' || ch == '\n') {
        emit("\n");
        line[line_length] = '\0';
        bool pending = studio_input(line);
        line_length = 0;
        if (!pending) prompt();
    } else if (ch == 8u || ch == 127u) {
        if (line_length > 0u) { --line_length; emit("\b \b"); }
    } else if (ch >= 32u && ch <= 126u) {
        if (line_length < MAX_LINE - 1u) {
            line[line_length++] = (char)ch;
            emit_char((char)ch);
        }
    }
}
void init(void)
{
    line_length = 0;
    studio_active=false;studio_path_mode=0;
    last_was_cr = false;
    waiting_fs = false;
    waiting_app = false;
    waiting_exec_fs = false;
    waiting_native_fs = false;
    waiting_trusted_fs = false;
    waiting_python_fs=waiting_python=false;cc_pending=ld_pending=0;
    editor_active=editor_redraw=editor_run_after_save=false;editor_request=ED_IDLE;editor_escape=0;
    editor_paste=editor_autoindent=editor_show_spaces=false;rx_dropped_seen=0;
    awaiting_sequence = 0;
    awaiting_app_sequence = 0;
    emit("\n=============================================\n");
    emit("  MICRO-OS v2.0-preview | seL4 Microkit 2.4.0\n");
    emit("  Micro Edit + Python + MCC + MicroLibC SDK\n");
    emit("=============================================\n");
    emit("Welcome! Type 'studio' for Micro Studio, or 'help'.\n\n");
    prompt();
    microkit_notify(CH_UART_DRIVER);
}
static void process_input(void)
{
    ring_t *rx=(ring_t*)rx_ring_vaddr;
    uint8_t byte;
    uint32_t lost=__atomic_load_n(&rx->dropped,__ATOMIC_RELAXED);
    if(lost!=rx_dropped_seen){
        rx_dropped_seen=lost;
        /* Don't interpret corrupted queued text as commands/shortcuts. */
        while(ring_pop(rx,&byte)){}
        last_was_cr=false;
        if(editor_active){editor_paste=false;editor_escape=0;
            editor_message("UART input lost; pending input discarded. Review buffer.");}
        else {line_length=0;emit("\nUART input lost; pending input discarded.\n");
            if(!waiting_fs && !waiting_app && !waiting_python)prompt();}
    }
    /* Leave typeahead queued during asynchronous FS/app operations. */
    while(!waiting_fs && !waiting_app && !waiting_python && ring_pop(rx,&byte))handle_input(byte);
    if(!editor_paste)editor_draw();
    microkit_notify(CH_UART_DRIVER);
}
static void service_notified(microkit_channel channel)
{
    if(channel==CH_PYTHON && python_mailbox_vaddr) {
        python_mailbox_t *p=(python_mailbox_t*)python_mailbox_vaddr;
        if(waiting_python && __atomic_load_n(&p->response_seq,__ATOMIC_ACQUIRE)==awaiting_python_seq){
            waiting_python=false;
            p->output[PY_OUTPUT_CAP-1]=0;
            emit(p->output);
            if(p->truncated)emit("\n[Python output truncated]\n");
            if(python_check_only)emit(p->status==PY_OK?"\n[Python] Syntax check passed.\n":"\n[Python] Syntax check failed.\n");
            else emit(p->status==PY_OK?"\n[Python] Program finished.\n":"\n[Python] Program failed.\n");
            prompt();microkit_notify(CH_UART_DRIVER);
        }
    } else if (channel == CH_APPMANAGER) {
        app_mailbox_t *m = (app_mailbox_t *)app_mailbox_vaddr;
        uint32_t done = __atomic_load_n(&m->response_seq, __ATOMIC_ACQUIRE);
        if (waiting_app && done == awaiting_app_sequence) {
            waiting_app = false;
            emit(m->reply);
            prompt();
            microkit_notify(CH_UART_DRIVER);
        }
    } else if (channel == CH_FILESYSTEM) {
        fs_mailbox_t *m = (fs_mailbox_t *)fs_mailbox_vaddr;
        uint32_t done = __atomic_load_n(&m->response_seq, __ATOMIC_ACQUIRE);
        if (waiting_fs && done == awaiting_sequence) {
            waiting_fs = false;
            if(editor_reply(m)){microkit_notify(CH_UART_DRIVER);return;}
            if(ld_pending){
                if(ld_reply(m))return;
            } else if(cc_pending){
                if(cc_reply(m))return;
            } else if(waiting_python_fs){
                waiting_python_fs=false;
                if(equals(m->reply,"OK") && m->edit_length<PY_SOURCE_CAP){
                    python_mailbox_t *p=(python_mailbox_t*)python_mailbox_vaddr;
                    p->source_length=m->edit_length;
                    p->check_only=python_check_only?1u:0u;
                    copy_bounded(p->path,sizeof(p->path),python_path);
                    p->path[PY_PATH_CAP-1]=0;
                    for(unsigned i=0;i<m->edit_length;i++)p->source[i]=m->edit_text[i];
                    p->source[m->edit_length]=0;
                    awaiting_python_seq=__atomic_load_n(&p->request_seq,__ATOMIC_RELAXED)+1u;
                    waiting_python=true;
                    __atomic_store_n(&p->request_seq,awaiting_python_seq,__ATOMIC_RELEASE);
                    microkit_notify(CH_PYTHON);return;
                }
                emit(equals(m->reply,"NEW")?"python: source file not found\n":starts_with(m->reply,"ERR:")?m->reply+4:"python: invalid source\n");
            } else if(waiting_trusted_fs){
                if(trusted_reply(m->reply))return;
            } else if (waiting_native_fs) {
                waiting_native_fs = false;
                if (starts_with(m->reply, "OK:")) {
                    uint8_t *code=(uint8_t *)native_code_vaddr;
                    native_image_info_t info;
                    if (native_parse_b64_ex(m->reply+3, code, &info)) {
#ifdef __aarch64__
                        /* Clean D-cache lines containing freshly written code.
                         * Future functions might cross a 64-byte line. */
                        uintptr_t start=(native_code_vaddr + info.entry_offset);
                        uintptr_t end=start+(info.uses_multi_console?NATIVE_MULTI_CODE_SIZE:
                                            info.uses_console?NATIVE_ABI_CODE_SIZE:
                                            info.writes_data?NATIVE_CODE_SIZE:
                                            info.takes_argument?12u:8u);
                        for (uintptr_t a=start&~(uintptr_t)63u; a<end; a+=64u)
                            __asm__ volatile("dc cvau, %0" :: "r"(a) : "memory");
                        __asm__ volatile("dsb ish" ::: "memory");
#endif
                        char runargs[32];
                        unsigned pos=0;
                        unsigned entry=info.entry_offset;
                        /* Accepted entries: 120, 124, 128, 136, or 144. */
                        char reverse[12]; unsigned k=0, x=entry;
                        do { reverse[k++]=(char)('0'+(x%10u)); x/=10u; } while(x);
                        while(k) runargs[pos++]=reverse[--k];
                        runargs[pos++]=' ';
                        k=0; x=native_input;
                        do { reverse[k++]=(char)('0'+(x%10u)); x/=10u; } while(x);
                        while(k) runargs[pos++]=reverse[--k];
                        runargs[pos]='\0';
                        if (start_app_command("elfrun", runargs)) {
                            microkit_notify(CH_UART_DRIVER);
                            return;
                        }
                    } else {
                        emit("elfrun: unsupported ELF or unsafe machine instructions.\n");
                    }
                } else {
                    emit(starts_with(m->reply, "ERR:") ? m->reply+4 : "elfrun: filesystem error\n");
                }
            } else if (waiting_exec_fs) {
                waiting_exec_fs = false;
                if (starts_with(m->reply, "OK:")) {
                    /* Files are data, not native ELF code; the script VM interprets. */
                    if (start_app_command("exec", m->reply + 3)) {
                        microkit_notify(CH_UART_DRIVER);
                        return;
                    }
                } else {
                    emit(starts_with(m->reply, "ERR:") ? m->reply + 4 : "exec: filesystem error\n");
                }
            } else {
                emit(m->reply);
            }
            prompt();
            microkit_notify(CH_UART_DRIVER);
        }
    }
}

void notified(microkit_channel channel)
{
    if(channel!=CH_UART_DRIVER)service_notified(channel);
    process_input();
}
