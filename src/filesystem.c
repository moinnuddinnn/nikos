/* Micro-OS v1.9.10: private hierarchical filesystem + crash-recoverable snapshots.
 * Files live in this PD's RAM; sync copies a whole snapshot to a VirtIO block
 * driver PD using a separate one-page mailbox and notifications.
 * Two alternating on-disk slots; payload first, checksum header last.
 */
#include <stdint.h>
#include <stdbool.h>
#include <microkit.h>
#include "fs_protocol.h"
#include "block_protocol.h"
#include "sdk_fs.h"
uintptr_t sdk_fs_server_vaddr=0;

#define CH_TERMINAL 0
#define CH_BLOCK 1
#define MAX_NODES 4096
#define POOL_CAP (4u*1024u*1024u)
#define ALLOC_UNIT 256u
#define NAME_CAP 24
#define FILE_CAP 16384
#define LEGACY_CAP 256

typedef struct {
    uint8_t used;
    uint8_t is_dir;
    uint8_t binary;
    int parent; /* root has parent 0 */
    unsigned size;
    char name[NAME_CAP];
    uint32_t offset, capacity; /* offset in packed data arena */
} node_t;

uintptr_t fs_mailbox_vaddr = 0; /* patched by Microkit via setvar_vaddr */
typedef struct {
    node_t nodes[MAX_NODES];
    int current_dir;
    uint32_t pool_used;
    unsigned char pool[POOL_CAP];
} fs_state_t;

#define DISK_BASE 8192u
#define META_BYTES (44u*MAX_NODES+8u)
#define PAYLOAD_SECTORS ((META_BYTES+POOL_CAP+511u)/512u)
#define SLOT_SECTORS (PAYLOAD_SECTORS + 1u)
#define DISK_MAGIC 0x534F524Du  /* 'MROS' stored little-endian */
#define DISK_VERSION 4u
_Static_assert(sizeof(node_t) == 44u && __builtin_offsetof(fs_state_t,pool)==META_BYTES && sizeof(fs_state_t)==META_BYTES+POOL_CAP, "disk layout");
_Static_assert(sizeof(fs_state_t) <= PAYLOAD_SECTORS * BLOCK_SIZE,
               "filesystem state too large for on-disk snapshot");

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t generation;
    uint32_t byte_length;
    uint32_t crc32;
} disk_header_t;

static fs_state_t live_state;
#define nodes live_state.nodes
#define current_dir live_state.current_dir

uintptr_t block_mailbox_vaddr = 0; /* setvar_vaddr from system.xml */
static bool dirty = false;
static bool disk_available = true;
static bool fs_ready = false;
static int active_slot = -1;
static uint32_t generation = 0;
static uint32_t block_seq = 0;
static uint32_t handled_block_seq = 0;
static disk_header_t headers[2];
static unsigned loading_slot = 0;
static unsigned saving_slot = 0;
static unsigned transfer_index = 0;
static disk_header_t pending_header;

typedef enum {
    BOOT_HEADER_0, BOOT_HEADER_1, BOOT_PAYLOAD, READY,
    SAVE_PAYLOAD, SAVE_HEADER
} fs_phase_t;
static fs_phase_t phase = BOOT_HEADER_0;

static uint32_t last_request = 0;
static unsigned reply_used = 0;
static fs_mailbox_t *mailbox(void) { return (fs_mailbox_t *)fs_mailbox_vaddr; }

static unsigned string_len(const char *s)
{
    unsigned n = 0;
    while (s[n] != '\0') ++n;
    return n;
}
static bool equals(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0' && *a == *b) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}
static void copy_bounded(char *to, unsigned cap, const char *from)
{
    unsigned i = 0;
    while (i + 1u < cap && from[i] != '\0') { to[i] = from[i]; ++i; }
    if (cap > 0u) to[i] = '\0';
}
static void reply_reset(void)
{
    reply_used = 0;
    mailbox()->reply[0] = '\0';
}
static void say(const char *s)
{
    while (*s != '\0' && reply_used + 1u < FS_REPLY_LEN) {
        mailbox()->reply[reply_used++] = *s++;
    }
    mailbox()->reply[reply_used] = '\0';
}
static void number(unsigned x)
{
    char buf[12];
    unsigned i = 0;
    do { buf[i++] = (char)('0' + (x % 10u)); x /= 10u; } while (x);
    while (i != 0u) { char out[2] = {buf[--i], '\0'}; say(out); }
}
/* Packed, variable-capacity RAM extents. No pointers are persisted. Each
 * resize shifts the tail and repairs offsets; callers must not retain pointers.
 * Capacity is rounded to 256 bytes, including the trailing NUL sentinel. */
static char *contents(unsigned f) { return (char *)live_state.pool + nodes[f].offset; }
static bool resize_extent(unsigned f, unsigned bytes)
{
    node_t *n=&nodes[f];
    unsigned cap=(bytes+ALLOC_UNIT-1u)&~(ALLOC_UNIT-1u);
    unsigned old=n->capacity, used=live_state.pool_used;
    if(cap==old)return true;
    if(cap>old && cap-old>POOL_CAP-used)return false;
    if(!old)n->offset=used;
    unsigned end=n->offset+old, tail=used-end;
    unsigned char *p=live_state.pool;
    if(cap>old){
        unsigned delta=cap-old;
        for(unsigned i=tail;i;i--)p[end+delta+i-1]=p[end+i-1];
        for(unsigned i=end;i<end+delta;i++)p[i]=0;
    }else{
        unsigned delta=old-cap;
        for(unsigned i=0;i<tail;i++)p[end-delta+i]=p[end+i];
        for(unsigned i=used-delta;i<used;i++)p[i]=0;
    }
    for(unsigned i=1;i<MAX_NODES;i++)if(i!=f && nodes[i].used && nodes[i].capacity && nodes[i].offset>=end)
        nodes[i].offset=nodes[i].offset-old+cap;
    live_state.pool_used=used-old+cap;
    n->capacity=cap;if(!cap)n->offset=0;
    return true;
}
static bool ensure_extent(unsigned f,unsigned size){return size<FILE_CAP && (nodes[f].capacity>size || resize_extent(f,size+1u));}
static void discard_node(unsigned f){resize_extent(f,0);nodes[f]=(node_t){0};dirty=true;}
static unsigned snapshot_length(void){return META_BYTES+live_state.pool_used;}
static int find_child(int parent, const char *name)
{
    for (int i = 1; i < MAX_NODES; ++i) {
        if (nodes[i].used && nodes[i].parent == parent && equals(nodes[i].name, name)) return i;
    }
    return -1;
}
static int new_node(int parent, const char *name, bool directory)
{
    for (int i = 1; i < MAX_NODES; ++i) {
        if (!nodes[i].used) {
            nodes[i].offset=nodes[i].capacity=0;
            if(!directory && !ensure_extent(i,0))return -1;
            nodes[i].used = true;
            dirty = true;
            nodes[i].is_dir = directory;
            nodes[i].binary = 0;
            nodes[i].parent = parent;
            nodes[i].size = 0;
            if(!directory)contents(i)[0] = '\0';
            copy_bounded(nodes[i].name, NAME_CAP, name);
            return i;
        }
    }
    return -1;
}
/* Resolve absolute and relative paths, including . and .., without libc. */
static int resolve(const char *path)
{
    int at = (path[0] == '/') ? 0 : current_dir;
    unsigned pos = 0;
    while (path[pos] != '\0') {
        while (path[pos] == '/') ++pos;
        if (path[pos] == '\0') break;
        char part[NAME_CAP];
        unsigned n = 0;
        while (path[pos] != '/' && path[pos] != '\0') {
            if (n + 1u >= NAME_CAP) return -1;
            part[n++] = path[pos++];
        }
        part[n] = '\0';
        if (!nodes[at].is_dir) return -1;
        if (equals(part, ".")) continue;
        if (equals(part, "..")) { at = nodes[at].parent; continue; }
        at = find_child(at, part);
        if (at < 0) return -1;
    }
    return at;
}
/* Split new object's path into its parent directory and final component. */
static bool parent_and_name(const char *path, int *parent, char name[NAME_CAP])
{
    unsigned len = string_len(path);
    if (len == 0u || len >= FS_PATH_LEN || path[len - 1u] == '/') return false;
    unsigned slash = len;
    while (slash != 0u && path[slash - 1u] != '/') --slash;
    unsigned leaf_len = len - slash;
    if (leaf_len == 0u || leaf_len >= NAME_CAP) return false;
    for (unsigned i = 0; i < leaf_len; ++i) name[i] = path[slash + i];
    name[leaf_len] = '\0';
    if (equals(name, ".") || equals(name, "..")) return false;
    if (slash == 0u) {
        *parent = current_dir;
    } else if (slash == 1u) {
        *parent = 0;
    } else {
        char directory[FS_PATH_LEN];
        for (unsigned i = 0; i < slash - 1u; ++i) directory[i] = path[i];
        directory[slash - 1u] = '\0';
        *parent = resolve(directory);
    }
    return *parent >= 0 && nodes[*parent].is_dir;
}
static void cmd_pwd(void)
{
    if (current_dir == 0) { say("/\n"); return; }
    static int chain[MAX_NODES];
    unsigned length = 0;
    int at = current_dir;
    while (at != 0 && length < MAX_NODES) {
        chain[length++] = at;
        at = nodes[at].parent;
    }
    while (length != 0u) { say("/"); say(nodes[chain[--length]].name); }
    say("\n");
}
static bool read_uint(const char **p,unsigned *out);
static void cmd_ls(const char *path,const char *page)
{
    int dir = resolve(path);
    if (dir < 0) { say("ls: path not found\n"); return; }
    if (!nodes[dir].is_dir) { say(nodes[dir].name); say("\n"); return; }
    unsigned found = 0, start=1;
    if(*page && (!read_uint(&page,&start)||*page||start<1||start>=MAX_NODES)){say("ls: invalid start index\n");return;}
    for (int i = (int)start; i < MAX_NODES; ++i) {
        if (nodes[i].used && nodes[i].parent == dir) {
            if (reply_used > 1400u) {
                say("... more: ls <path> ");number((unsigned)i);say("\n");
                break;
            }
            say(nodes[i].is_dir ? "d  " : "f  ");
            say(nodes[i].name);
            if (nodes[i].is_dir) say("/");
            else { say("  ("); number(nodes[i].size); say(" bytes)"); if(nodes[i].binary) say(" [binary]"); }
            say("\n");
            ++found;
        }
    }
    if (found == 0u) say("(empty)\n");
}
static void cmd_create(const char *path, bool directory)
{
    int parent;
    char name[NAME_CAP];
    if (!parent_and_name(path, &parent, name)) { say("invalid path or name (max 23 chars)\n"); return; }
    if (find_child(parent, name) >= 0) { say("already exists\n"); return; }
    if (new_node(parent, name, directory) < 0) { say("filesystem full (no free entries)\n"); return; }
    say(directory ? "directory created\n" : "file created\n");
}
static void cmd_cd(const char *path)
{
    int to = resolve(path[0] == '\0' ? "/" : path);
    if (to < 0) { say("cd: path not found\n"); return; }
    if (!nodes[to].is_dir) { say("cd: not a directory\n"); return; }
    current_dir = to;
    dirty = true;
    cmd_pwd();
}
static void cmd_cat(const char *path)
{
    int file = resolve(path);
    if (file < 0) { say("cat: file not found\n"); return; }
    if (nodes[file].is_dir) { say("cat: is a directory\n"); return; }
    if(nodes[file].binary) { say("cat: binary file; use hexview\n"); return; }
    unsigned count=nodes[file].size;
    if(count>900u) count=900u;
    for(unsigned i=0;i<count;i++){char c[2]={contents(file)[i],0};say(c);}
    if(count<nodes[file].size) say("\n... output truncated");
    say("\n");
}
/* Read-only machine-oriented operation for the script loader. */
static void cmd_load(const char *path)
{
    int file = resolve(path);
    if (file < 0) { say("ERR:program not found\n"); return; }
    if (nodes[file].is_dir) { say("ERR:path is a directory\n"); return; }
    if(nodes[file].binary){
        if(nodes[file].size>2048u){
            say("BIG:");
            mailbox()->binary_length=nodes[file].size;
            for(unsigned i=0;i<nodes[file].size;i++)mailbox()->edit_text[i]=contents(file)[i];
            return;
        }
        say("BIN:");
        mailbox()->binary_length=nodes[file].size;
        for(unsigned i=0;i<nodes[file].size;i++)mailbox()->reply[4+i]=contents(file)[i];
        return;
    }
    if(nodes[file].size>=FS_REPLY_LEN-3u){say("ERR:text too large for loader\n");return;}
    say("OK:");
    say(contents(file));
}
static void cmd_write(const char *path, const char *data, bool append)
{
    int file = resolve(path);
    bool created=file<0;
    if (file < 0) {
        int parent;
        char name[NAME_CAP];
        if (!parent_and_name(path, &parent, name)) { say("write: invalid path\n"); return; }
        file = new_node(parent, name, false);
        if (file < 0) { say("filesystem full\n"); return; }
    }
    if (nodes[file].is_dir) { say("write: cannot write a directory\n"); return; }
    if(append && nodes[file].binary){say("append: use hexappend for binary files\n");return;}
    unsigned extra = string_len(data);
    unsigned from = append ? nodes[file].size : 0u;
    if (from + extra >= FILE_CAP) { if(created)discard_node(file);say("file too large (maximum 16383 bytes)\n"); return; }
    if(!ensure_extent(file,from+extra)){if(created)discard_node(file);say("filesystem full (data arena)\n");return;}
    for (unsigned i = 0; i < extra; ++i) contents(file)[from + i] = data[i];
    nodes[file].binary = 0;
    nodes[file].size = from + extra;
    contents(file)[nodes[file].size] = '\0';
    resize_extent(file,nodes[file].size+1u);
    dirty = true;
    say("wrote "); number(extra); say(" bytes\n");
}
/* Editor transactions transfer the whole document, never a partial overwrite. */
static bool editor_text_ok(const char *text, unsigned n)
{
    for (unsigned i=0; i<n; ++i) {
        unsigned char c=(unsigned char)text[i];
        if (c!='\n' && c!='\t' && c!='\r' && (c<32 || c>126)) return false;
        if (c=='\r' && (i+1==n || text[i+1]!='\n')) return false;
    }
    return true;
}
static void cmd_editread(const char *path)
{
    fs_mailbox_t *m=mailbox();
    m->edit_length=0;
    int f=resolve(path);
    if (f<0) {
        int parent; char name[NAME_CAP];
        if (!parent_and_name(path,&parent,name)) { say("ERR:invalid path or missing parent\n"); return; }
        say("NEW"); return;
    }
    if (nodes[f].is_dir) { say("ERR:is a directory\n"); return; }
    if (nodes[f].binary || !editor_text_ok(contents(f),nodes[f].size)) { say("ERR:not an ASCII text file\n"); return; }
    /* Normalize CRLF in the edit buffer, without changing the disk on open. */
    for(unsigned i=0;i<nodes[f].size;i++) if(contents(f)[i]!='\r') m->edit_text[m->edit_length++]=contents(f)[i];
    m->edit_text[m->edit_length]=0;
    say("OK");
}
static void cmd_editwrite(const char *path)
{
    fs_mailbox_t *m=mailbox();
    unsigned n=m->edit_length;
    if(n>=FS_EDIT_CAP || n>=FILE_CAP || !editor_text_ok(m->edit_text,n)) { say("ERR:invalid editor buffer\n"); return; }
    int f=resolve(path);bool created=f<0;
    if(f>=0 && (nodes[f].is_dir || nodes[f].binary)) { say("ERR:cannot replace directory or binary file\n"); return; }
    if(f<0) {
        int parent;char name[NAME_CAP];
        if(!parent_and_name(path,&parent,name)){say("ERR:invalid path or missing parent\n");return;}
        f=new_node(parent,name,false);
        if(f<0){say("ERR:filesystem full\n");return;}
    }
    if(!ensure_extent(f,n)){if(created)discard_node(f);say("ERR:filesystem data full\n");return;}
    for(unsigned i=0;i<n;i++)contents(f)[i]=m->edit_text[i];
    contents(f)[n]=0; nodes[f].size=n; nodes[f].binary=0; resize_extent(f,n+1u); dirty=true;
    say("OK");
}
/* Atomic replacement of a compiler output. Preserve text files. */
static void cmd_binarywrite(const char *path){
    fs_mailbox_t *m=mailbox(); unsigned n=m->edit_length;
    if(!n||n>=FILE_CAP||n>=FS_EDIT_CAP){say("ERR:invalid binary length\n");return;}
    int f=resolve(path);bool created=f<0;
    if(f>=0&&(nodes[f].is_dir||!nodes[f].binary)){say("ERR:destination is not a binary file\n");return;}
    if(f<0){int parent;char name[NAME_CAP];if(!parent_and_name(path,&parent,name)){say("ERR:invalid output path\n");return;}f=new_node(parent,name,false);if(f<0){say("ERR:filesystem full\n");return;}}
    if(!ensure_extent(f,n)){if(created)discard_node(f);say("ERR:filesystem data full\n");return;}
    for(unsigned i=0;i<n;i++)contents(f)[i]=m->edit_text[i];
    contents(f)[n]=0;nodes[f].size=n;nodes[f].binary=1;resize_extent(f,n+1u);dirty=true;say("OK");
}
static void cmd_transfer(const char *source,const char *dest,bool move)
{
    int f=resolve(source),parent; char name[NAME_CAP];
    if(f<=0){say("source not found or root\n");return;}
    if(!dest[0] || string_len(dest)>=FS_PATH_LEN){say("invalid destination\n");return;}
    for(unsigned i=0;dest[i];i++)if(dest[i]==' '){say("paths cannot contain spaces\n");return;}
    if(resolve(dest)>=0){say("destination already exists\n");return;}
    if(!parent_and_name(dest,&parent,name)){say("invalid destination\n");return;}
    if(move){
        int at=parent;
        for(unsigned i=0;i<MAX_NODES;i++){
            if(at==f){say("cannot move directory into itself\n");return;}
            if(at==0)break;
            at=nodes[at].parent;
        }
        nodes[f].parent=parent;copy_bounded(nodes[f].name,NAME_CAP,name);dirty=true;say("moved\n");
    }else{
        if(nodes[f].is_dir){say("cp: directories not supported\n");return;}
        int to=new_node(parent,name,false);
        if(to<0){say("filesystem full\n");return;}
        if(!ensure_extent(to,nodes[f].size)){discard_node(to);say("filesystem data full\n");return;}
        nodes[to].size=nodes[f].size;nodes[to].binary=nodes[f].binary;
        for(unsigned i=0;i<=nodes[f].size;i++)contents(to)[i]=contents(f)[i];
        say("copied\n");
    }
}
static int hex_digit(char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
static void cmd_hexwrite(const char *path,const char *data,bool append){
    unsigned n=string_len(data);
    if(!n || n%2){say("hexwrite: expected even hex digits\n");return;}
    for(unsigned i=0;i<n;i++)if(hex_digit(data[i])<0){say("hexwrite: invalid hex digit\n");return;}
    int file=resolve(path);bool created=file<0;
    if(file>=0 && nodes[file].is_dir){say("hexwrite: is a directory\n");return;}
    unsigned from=(append&&file>=0)?nodes[file].size:0;
    if(from+n/2>=FILE_CAP){say("file too large (maximum 16383 bytes)\n");return;}
    if(file<0){int parent;char name[NAME_CAP];if(!parent_and_name(path,&parent,name)){say("hexwrite: invalid path\n");return;}file=new_node(parent,name,false);if(file<0){say("filesystem full\n");return;}}
    if(!ensure_extent(file,from+n/2)){if(created)discard_node(file);say("filesystem data full\n");return;}
    for(unsigned i=0;i<n/2;i++)contents(file)[from+i]=(char)((hex_digit(data[2*i])<<4)|hex_digit(data[2*i+1]));
    nodes[file].size=from+n/2;contents(file)[nodes[file].size]=0;nodes[file].binary=1;resize_extent(file,nodes[file].size+1u);dirty=true;
    say("wrote ");number(n/2);say(" binary bytes\n");
}
static void cmd_hexview(const char *path){
    int f=resolve(path);if(f<0||nodes[f].is_dir){say("hexview: file not found\n");return;}
    const char *digits="0123456789abcdef";unsigned n=nodes[f].size;if(n>256)n=256;
    for(unsigned i=0;i<n;i++){uint8_t b=(uint8_t)contents(f)[i];char x[4]={digits[b>>4],digits[b&15],(i%16==15)?'\n':' ',0};say(x);}
    if(n%16)say("\n");
    if(n<nodes[f].size)say("... first 256 bytes only\n");
}
/* Terminal-owned file handles. Position and permissions live in the FS PD,
 * not on disk. Handles are invalidated at reboot; deletion while open is denied. */
#define FD_COUNT 8u
#define FD_IO_MAX 256u
static struct { bool used, writable; unsigned node, pos; } handles[FD_COUNT];

static bool read_uint(const char **p, unsigned *out)
{
    while (**p==' ') ++*p;
    if (**p<'0'||**p>'9') return false;
    unsigned n=0;
    while (**p>='0'&&**p<='9') {
        unsigned digit=(unsigned)(**p-'0');
        if (n>(UINT32_MAX-digit)/10u) return false;
        n=n*10u+digit; ++*p;
    }
    if (**p && **p!=' ') return false;
    while (**p==' ') ++*p;
    *out=n; return true;
}
static int fd_index(const char *s)
{
    unsigned fd;
    if (!read_uint(&s,&fd)||*s||fd<3u||fd>=3u+FD_COUNT||!handles[fd-3u].used) return -1;
    return (int)(fd-3u);
}
static void cmd_stat(const char *path)
{
    int f=resolve(path);
    if(f<0){say("stat: path not found\n");return;}
    say(nodes[f].is_dir?"directory ":nodes[f].binary?"binary file ":"text file ");
    say("size=");number(nodes[f].size);say(" bytes\n");
}
static void cmd_open(const char *path,const char *mode)
{
    bool wr=equals(mode,"rw");
    if(!wr&&!equals(mode,"r")){say("open: mode must be r or rw\n");return;}
    int f=resolve(path);
    if(f<0||nodes[f].is_dir){say("open: file not found or directory\n");return;}
    for(unsigned i=0;i<FD_COUNT;i++)if(!handles[i].used){
        handles[i].used=true;handles[i].writable=wr;handles[i].node=(unsigned)f;handles[i].pos=0;
        say("fd=");number(i+3u);say("\n");return;
    }
    say("open: no free descriptors\n");
}
static void cmd_fd(const char *op,const char *fd_text,const char *data)
{
    int fd=fd_index(fd_text);
    if(fd<0){say("invalid file descriptor\n");return;}
    unsigned h=(unsigned)fd,f=handles[h].node,pos=handles[h].pos;
    if(pos>nodes[f].size)pos=handles[h].pos=nodes[f].size;
    if(equals(op,"close")){handles[h].used=false;say("closed\n");return;}
    if(equals(op,"seek")){
        unsigned n;if(!read_uint(&data,&n)||*data||n>nodes[f].size){say("seek: offset outside file\n");return;}
        handles[h].pos=n;say("offset=");number(n);say("\n");return;
    }
    if(equals(op,"read")){
        mailbox()->edit_length=0;
        unsigned n;if(!read_uint(&data,&n)||*data||n>FD_IO_MAX){say("read: count must be 0..256\n");return;}
        if(pos>=nodes[f].size)n=0;else if(n>nodes[f].size-pos)n=nodes[f].size-pos;
        static const char hex[]="0123456789abcdef";
        mailbox()->edit_length=n;
        for(unsigned i=0;i<n;i++){
            unsigned c=(uint8_t)contents(f)[pos+i];mailbox()->edit_text[i]=(char)c;
            char b[4]={hex[c>>4],hex[c&15u],' ',0};say(b);
        }
        if(n)say("\n");
        handles[h].pos=pos+n;say("read ");number(n);say(" bytes; offset=");number(handles[h].pos);say("\n");return;
    }
    if(equals(op,"writefd")){
        if(!handles[h].writable){say("writefd: read-only descriptor\n");return;}
        unsigned len=string_len(data);
        if(!len||len%2u){say("writefd: expected even hex digits\n");return;}
        for(unsigned i=0;i<len;i++)if(hex_digit(data[i])<0){say("writefd: invalid hex\n");return;}
        unsigned n=len/2u;
        if(pos>nodes[f].size||n>=FILE_CAP-pos){say("writefd: invalid offset or file too large\n");return;}
        if(!ensure_extent(f,pos+n)){say("filesystem data full\n");return;}
        for(unsigned i=0;i<n;i++)contents(f)[pos+i]=(char)((hex_digit(data[i*2])<<4)|hex_digit(data[i*2+1]));
        handles[h].pos=pos+n;if(handles[h].pos>nodes[f].size)nodes[f].size=handles[h].pos;
        contents(f)[nodes[f].size]=0;nodes[f].binary=1;dirty=true;
        say("wrote ");number(n);say(" bytes; offset=");number(handles[h].pos);say("\n");return;
    }
}

static bool sdk_node_open(unsigned f);
static void cmd_remove(const char *path, bool want_directory)
{
    int target = resolve(path);
    if (target < 0) { say("path not found\n"); return; }
    if (target == 0) { say("cannot remove filesystem root\n"); return; }
    if (nodes[target].is_dir != want_directory) {
        say(want_directory ? "rmdir: not a directory\n" : "rm: is a directory\n");
        return;
    }
    if (want_directory) {
        if (target == current_dir) { say("rmdir: cannot remove working directory\n"); return; }
        for (int i = 1; i < MAX_NODES; ++i) {
            if (nodes[i].used && nodes[i].parent == target) {
                say("rmdir: directory not empty\n"); return;
            }
        }
    }
    for (unsigned i=0;i<FD_COUNT;i++) if(handles[i].used && handles[i].node==(unsigned)target) {
        say("rm: file is open\n");return;
    }
    if(sdk_node_open((unsigned)target)){say("rm: file is open\n");return;}
    discard_node(target);
    dirty = true;
    say("removed\n");
}
static void cmd_fsinfo(void)
{
    unsigned files = 0, dirs = 0, bytes = 0;
    for (int i = 0; i < MAX_NODES; ++i) {
        if (nodes[i].used) {
            if (nodes[i].is_dir) ++dirs;
            else { ++files; bytes += nodes[i].size; }
        }
    }
    say("MicroFS: "); number(files); say(" files, "); number(dirs);
    say(" directories, "); number(bytes); say(" data bytes\n");
    say("Capacity: "); number(MAX_NODES); say(" entries, ");
    number(FILE_CAP - 1u); say(" bytes per file. ");
    say("\nFree entries: ");number(MAX_NODES-files-dirs);say("; arena allocated: ");number(live_state.pool_used);say(" / ");number(POOL_CAP);say(" bytes.\n");
    say(dirty ? "UNSAVED changes (run sync).\n" : "No unsaved changes.\n");
}

static void copy_bytes(void *dst, const void *src, unsigned count)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}
static void zero_bytes(void *dst, unsigned count)
{
    uint8_t *d = (uint8_t *)dst;
    for (unsigned i = 0; i < count; ++i) d[i] = 0;
}
/* CRC32 of raw AArch64 C layout, protected by format version/size. */
static uint32_t crc32_state(unsigned length)
{
    const uint8_t *src = (const uint8_t *)&live_state;
    uint32_t crc = 0xffffffffu;
    for (unsigned i = 0; i < length; ++i) {
        crc ^= src[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
        }
    }
    return ~crc;
}
static bool header_valid(const disk_header_t *h)
{
    return h->magic == DISK_MAGIC && h->version == DISK_VERSION &&
           h->byte_length >= META_BYTES && h->byte_length <= sizeof(live_state) && h->generation != 0u;
}
static bool has_nul(const char *buf, unsigned cap)
{
    for (unsigned i = 0; i < cap; ++i) if (buf[i] == '\0') return true;
    return false;
}
static bool state_valid(unsigned length)
{
    if(live_state.pool_used>POOL_CAP || live_state.pool_used%ALLOC_UNIT || length!=snapshot_length())return false;
    static unsigned char seen[POOL_CAP/ALLOC_UNIT];
    zero_bytes(seen,sizeof seen);
    unsigned allocated=0;
    if(nodes[0].capacity || nodes[0].offset || nodes[0].size)return false;
    if (nodes[0].used!=1 || nodes[0].is_dir!=1 || nodes[0].binary || nodes[0].parent != 0) return false;
    if (current_dir < 0 || current_dir >= MAX_NODES ||
        !nodes[current_dir].used || !nodes[current_dir].is_dir) return false;
    for (int i = 1; i < MAX_NODES; ++i) {
        if (!nodes[i].used) continue;
        node_t *n=&nodes[i];
        if(n->used!=1 || n->is_dir>1 || n->binary>1 || !has_nul(n->name,NAME_CAP) || !n->name[0])return false;
        if(n->is_dir){if(n->capacity||n->offset||n->size)return false;}
        else {
            if(!n->capacity || n->capacity>FILE_CAP || n->capacity%ALLOC_UNIT || n->offset%ALLOC_UNIT || n->size>=n->capacity || n->offset>live_state.pool_used || n->capacity>live_state.pool_used-n->offset)return false;
            for(unsigned j=n->offset/ALLOC_UNIT;j<(n->offset+n->capacity)/ALLOC_UNIT;j++){if(seen[j])return false;seen[j]=1;}
            allocated+=n->capacity;
        }
        if (nodes[i].parent < 0 || nodes[i].parent >= MAX_NODES ||
            !nodes[nodes[i].parent].used || !nodes[nodes[i].parent].is_dir ||
            !has_nul(nodes[i].name, NAME_CAP) ||
            nodes[i].binary > 1u || nodes[i].size >= FILE_CAP ||
            (!nodes[i].is_dir && contents(i)[nodes[i].size] != '\0')) return false;
        int ancestor=i;
        for (unsigned depth=0; ancestor!=0; ++depth) {
            if (depth>=MAX_NODES || ancestor<0 || ancestor>=MAX_NODES || !nodes[ancestor].used) return false;
            ancestor=nodes[ancestor].parent;
        }
    }
    return allocated==live_state.pool_used;
}
static block_mailbox_t *block(void)
{
    return (block_mailbox_t *)block_mailbox_vaddr;
}
static void send_sector(uint32_t op, uint64_t sector, const uint8_t *bytes)
{
    block_mailbox_t *b = block();
    b->operation = op;
    b->sector = sector;
    if (bytes != 0) copy_bytes(b->data, bytes, BLOCK_SIZE);
    ++block_seq;
    __atomic_store_n(&b->request_seq, block_seq, __ATOMIC_RELEASE);
    microkit_notify(CH_BLOCK);
}
static void send_boot_payload(void)
{
    send_sector(BLOCK_READ, DISK_BASE + (uint64_t)loading_slot * SLOT_SECTORS +
                1u + transfer_index, 0);
}
static void send_save_payload(void)
{
    uint8_t sector[BLOCK_SIZE];
    zero_bytes(sector, BLOCK_SIZE);
    unsigned offset = transfer_index * BLOCK_SIZE;
    if (offset < pending_header.byte_length) {
        unsigned count = pending_header.byte_length - offset;
        if (count > BLOCK_SIZE) count = BLOCK_SIZE;
        copy_bytes(sector, (uint8_t *)&live_state + offset, count);
    }
    send_sector(BLOCK_WRITE, DISK_BASE + (uint64_t)saving_slot * SLOT_SECTORS +
                1u + transfer_index, sector);
}
static void seed_filesystem(void)
{
    zero_bytes(&live_state, sizeof(live_state));
    nodes[0].used = true;
    nodes[0].is_dir = true;
    nodes[0].parent = 0;
    int home = new_node(0, "home", true);
    int sys = new_node(0, "system", true);
    if (home > 0) {
        int f = new_node(home, "readme.txt", false);
        if (f > 0) {
            const char *text = "Welcome to Micro-OS v1.9.10. Run sync to save on disk!";
            copy_bounded(contents(f), FILE_CAP, text);
            nodes[f].size = string_len(contents(f));
        }
    }
    if (sys > 0) {
        int f = new_node(sys, "version.txt", false);
        if (f > 0) {
            const char *text = "Micro-OS v1.9.10 / seL4 Microkit 2.4.0";
            copy_bounded(contents(f), FILE_CAP, text);
            nodes[f].size = string_len(contents(f));
        }
    }
    dirty = true;
    active_slot = -1;
    generation = 0;
}
static void service_pending_terminal(void);
static void finish_boot(bool loaded)
{
    if (!loaded) {
        seed_filesystem();
        microkit_dbg_puts("[FS] No valid disk snapshot, using fresh filesystem\n");
    } else {
        dirty = false;
        microkit_dbg_puts("[FS] Restored filesystem from persistent disk\n");
    }
    fs_ready = true;
    phase = READY;
    service_pending_terminal();
}
static void select_boot_slot(void)
{
    bool a = header_valid(&headers[0]);
    bool b = header_valid(&headers[1]);
    if (!a && !b) { finish_boot(false); return; }
    loading_slot = a && (!b || headers[0].generation >= headers[1].generation)
                    ? 0u : 1u;
    zero_bytes(&live_state,META_BYTES);
    transfer_index = 0;
    phase = BOOT_PAYLOAD;
    send_boot_payload();
}
static void complete_terminal_request(void)
{
    __atomic_store_n(&mailbox()->response_seq, last_request, __ATOMIC_RELEASE);
    microkit_notify(CH_TERMINAL);
}
static void fail_save(void)
{
    disk_available = false;
    phase = READY;
    reply_reset();
    say("sync failed: block I/O error. Changes remain in RAM.\n");
    complete_terminal_request();
}
static void on_block_response(void)
{
    block_mailbox_t *b = block();
    uint32_t seq = __atomic_load_n(&b->response_seq, __ATOMIC_ACQUIRE);
    if (seq == handled_block_seq || seq != block_seq) return;
    handled_block_seq = seq;
    if (b->status != BLOCK_OK) {
        if (phase == BOOT_HEADER_0 || phase == BOOT_HEADER_1 || phase == BOOT_PAYLOAD) {
            disk_available = false;
            finish_boot(false);
        } else if (phase == SAVE_PAYLOAD || phase == SAVE_HEADER) {
            fail_save();
        }
        return;
    }
    if (phase == BOOT_HEADER_0) {
        copy_bytes(&headers[0], b->data, sizeof(disk_header_t));
        phase = BOOT_HEADER_1;
        send_sector(BLOCK_READ, DISK_BASE + SLOT_SECTORS, 0);
    } else if (phase == BOOT_HEADER_1) {
        copy_bytes(&headers[1], b->data, sizeof(disk_header_t));
        select_boot_slot();
    } else if (phase == BOOT_PAYLOAD) {
        unsigned offset = transfer_index * BLOCK_SIZE;
        if (offset < headers[loading_slot].byte_length) {
            unsigned count = headers[loading_slot].byte_length - offset;
            if (count > BLOCK_SIZE) count = BLOCK_SIZE;
            copy_bytes((uint8_t *)&live_state + offset, b->data, count);
        }
        if (++transfer_index < (headers[loading_slot].byte_length+511u)/512u) {
            send_boot_payload();
        } else if (crc32_state(headers[loading_slot].byte_length) == headers[loading_slot].crc32 && state_valid(headers[loading_slot].byte_length)) {
            active_slot = (int)loading_slot;
            generation = headers[loading_slot].generation;
            finish_boot(true);
        } else {
            /* Try previous valid checkpoint if latest was torn/corrupted. */
            headers[loading_slot].magic = 0;
            select_boot_slot();
        }
    } else if (phase == SAVE_PAYLOAD) {
        if (++transfer_index < (pending_header.byte_length+511u)/512u) {
            send_save_payload();
        } else {
            uint8_t hdr[BLOCK_SIZE];
            zero_bytes(hdr, BLOCK_SIZE);
            copy_bytes(hdr, &pending_header, sizeof(pending_header));
            phase = SAVE_HEADER;
            send_sector(BLOCK_WRITE, DISK_BASE + (uint64_t)saving_slot * SLOT_SECTORS, hdr);
        }
    } else if (phase == SAVE_HEADER) {
        active_slot = (int)saving_slot;
        generation = pending_header.generation;
        dirty = false;
        phase = READY;
        reply_reset();
        say("Filesystem saved successfully (slot ");
        number(saving_slot);
        say(", generation ");
        number(generation);
        say(").\n");
        complete_terminal_request();
    }
}
static void cmd_diskinfo(void)
{
    if (!disk_available) {
        say("virtio-blk: unavailable (RAM-only mode)\n");
        return;
    }
    say("virtio-blk: available, ");
    number((unsigned)block()->capacity);
    say(" sectors of 512 bytes. Checkpoint generation ");
    number(generation);
    say(". Active slot ");
    if (active_slot < 0) say("none");
    else number((unsigned)active_slot);
    say(".\n");
}
static void begin_sync(void)
{
    if (!disk_available) {
        say("sync unavailable: no working VirtIO block device.\n");
        return;
    }
    if (generation == UINT32_MAX) { say("sync: checkpoint generation exhausted\n"); return; }
    if (block()->capacity < DISK_BASE + 2u * SLOT_SECTORS) { say("sync: disk too small for MicroFS v4\n"); return; }
    saving_slot = (active_slot == 0) ? 1u : 0u;
    transfer_index = 0;
    pending_header.magic = DISK_MAGIC;
    pending_header.version = DISK_VERSION;
    pending_header.generation = generation + 1u;
    
    pending_header.byte_length = snapshot_length();
    pending_header.crc32 = crc32_state(pending_header.byte_length);
    phase = SAVE_PAYLOAD;
    send_save_payload();
}
static void dispatch(void)
{
    fs_mailbox_t *m = mailbox();
    reply_reset();
    m->binary_length=0;
    if (equals(m->operation, "ls")) cmd_ls(m->path,m->data);
    else if (equals(m->operation, "pwd")) cmd_pwd();
    else if (equals(m->operation, "mkdir")) cmd_create(m->path, true);
    else if (equals(m->operation, "touch")) cmd_create(m->path, false);
    else if (equals(m->operation, "cd")) cmd_cd(m->path);
    else if (equals(m->operation, "cat")) cmd_cat(m->path);
    else if (equals(m->operation, "editread")) cmd_editread(m->path);
    else if (equals(m->operation, "editwrite")) cmd_editwrite(m->path);
    else if (equals(m->operation, "binarywrite")) cmd_binarywrite(m->path);
    else if (equals(m->operation, "cp")) cmd_transfer(m->path,m->data,false);
    else if (equals(m->operation, "mv")) cmd_transfer(m->path,m->data,true);
    else if (equals(m->operation, "stat")) cmd_stat(m->path);
    else if (equals(m->operation, "open")) cmd_open(m->path,m->data);
    else if (equals(m->operation, "read") || equals(m->operation, "seek") || equals(m->operation, "writefd") || equals(m->operation, "close")) cmd_fd(m->operation,m->path,m->data);
    else if (equals(m->operation, "load")) cmd_load(m->path);
    else if (equals(m->operation, "write")) cmd_write(m->path, m->data, false);
    else if (equals(m->operation, "append")) cmd_write(m->path, m->data, true);
    else if (equals(m->operation, "hexwrite")) cmd_hexwrite(m->path,m->data,false);
    else if (equals(m->operation, "hexappend")) cmd_hexwrite(m->path,m->data,true);
    else if (equals(m->operation, "hexview")) cmd_hexview(m->path);
    else if (equals(m->operation, "rm")) cmd_remove(m->path, false);
    else if (equals(m->operation, "rmdir")) cmd_remove(m->path, true);
    else if (equals(m->operation, "fsinfo")) cmd_fsinfo();
    else if (equals(m->operation, "diskinfo")) cmd_diskinfo();
    else if (equals(m->operation, "sync")) begin_sync();
    else say("filesystem: unknown operation\n");
}
static void service_pending_terminal(void)
{
    if (!fs_ready || phase != READY) return;
    uint32_t seq = __atomic_load_n(&mailbox()->request_seq, __ATOMIC_ACQUIRE);
    if (seq == last_request) return; /* duplicate/coalesced notification */
    last_request = seq;
    dispatch();
    if (phase == READY) complete_terminal_request();
}
/* One dedicated table for the currently executing trusted SDK application.
 * Shell handles are separate. Calls are synchronous and bounded; no disk I/O
 * or waiting for another notification inside protected(). */
#define SDK_FD_COUNT 8u
static struct { bool used; unsigned node, pos, flags; } sdk_handles[SDK_FD_COUNT];
static bool sdk_node_open(unsigned f){for(unsigned i=0;i<SDK_FD_COUNT;i++)if(sdk_handles[i].used&&sdk_handles[i].node==f)return true;return false;}
static void sdk_fs_dispatch(mos_fs_request_t *r)
{
    r->status=0; r->result=0;
    if(r->op==MOS_FS_RESET){zero_bytes(sdk_handles,sizeof sdk_handles);return;}
    if(!fs_ready || phase!=READY){r->status=MOS_FE_BUSY;return;}
    if(r->op==MOS_FS_REMOVE||r->op==MOS_FS_RENAME){
        unsigned len=0;while(len<MOS_FS_PATH&&r->path[len])len++;
        if(len==MOS_FS_PATH){r->status=MOS_FE_NAMETOOLONG;return;}
        if(!len){r->status=MOS_FE_NOENT;return;}
        int f=resolve(r->path);
        if(f<0){r->status=MOS_FE_NOENT;return;}
        if(nodes[f].is_dir){r->status=MOS_FE_ISDIR;return;}
        if(sdk_node_open((unsigned)f)){r->status=MOS_FE_BUSY;return;}
        for(unsigned i=0;i<FD_COUNT;i++)if(handles[i].used&&handles[i].node==(unsigned)f){r->status=MOS_FE_BUSY;return;}
        if(r->op==MOS_FS_REMOVE){discard_node(f);dirty=true;return;}
        const char *dest=(const char*)r->data;
        len=0;while(len<MOS_FS_PATH&&dest[len])len++;
        if(len==MOS_FS_PATH){r->status=MOS_FE_NAMETOOLONG;return;}
        if(!len){r->status=MOS_FE_INVAL;return;}
        for(unsigned i=0;i<len;i++)if((unsigned char)dest[i]<33||(unsigned char)dest[i]>126){r->status=MOS_FE_INVAL;return;}
        int old=resolve(dest);if(old==f)return;
        if(old>=0){r->status=MOS_FE_EXIST;return;}
        int parent;char name[NAME_CAP];
        if(!parent_and_name(dest,&parent,name)){r->status=MOS_FE_NOENT;return;}
        nodes[f].parent=parent;copy_bounded(nodes[f].name,NAME_CAP,name);dirty=true;return;
    }
    if(r->op==MOS_FS_OPEN){
        unsigned flags=r->flags;
        if((flags&~MOS_FS_FLAGS)||!(flags&(MOS_FS_READ|MOS_FS_WRITE))||
           ((flags&(MOS_FS_CREATE|MOS_FS_TRUNC|MOS_FS_APPEND))&&!(flags&MOS_FS_WRITE))){r->status=MOS_FE_INVAL;return;}
        unsigned len=0;while(len<MOS_FS_PATH&&r->path[len])len++;
        if(len==MOS_FS_PATH){r->status=MOS_FE_NAMETOOLONG;return;}
        if(!len){r->status=MOS_FE_NOENT;return;}
        unsigned h=0;while(h<SDK_FD_COUNT&&sdk_handles[h].used)h++;
        if(h==SDK_FD_COUNT){r->status=MOS_FE_MFILE;return;}
        int f=resolve(r->path);
        if(f<0 && (flags&MOS_FS_CREATE)){
            int parent;char name[NAME_CAP];
            if(!parent_and_name(r->path,&parent,name)){r->status=MOS_FE_NOENT;return;}
            f=new_node(parent,name,false);
            if(f<0){r->status=MOS_FE_NOSPC;return;}
        }
        if(f<0){r->status=MOS_FE_NOENT;return;}
        if(nodes[f].is_dir){r->status=MOS_FE_ISDIR;return;}
        if(flags&MOS_FS_TRUNC){resize_extent(f,1);nodes[f].size=0;contents(f)[0]=0;nodes[f].binary=!!(flags&MOS_FS_BINARY);dirty=true;}
        sdk_handles[h].used=true;sdk_handles[h].flags=flags;sdk_handles[h].node=(unsigned)f;
        sdk_handles[h].pos=(flags&MOS_FS_APPEND)&&!(flags&MOS_FS_READ)?nodes[f].size:0;
        r->result=h+1;return;
    }
    if(!r->handle||r->handle>SDK_FD_COUNT||!sdk_handles[r->handle-1].used){r->status=MOS_FE_BADF;return;}
    unsigned h=r->handle-1,f=sdk_handles[h].node,pos=sdk_handles[h].pos,flags=sdk_handles[h].flags;
    if(!nodes[f].used||nodes[f].is_dir){r->status=MOS_FE_BADF;return;}
    switch(r->op){
    case MOS_FS_CLOSE:sdk_handles[h].used=false;return;
    case MOS_FS_TELL:r->result=pos;return;
    case MOS_FS_SEEK:{
        int64_t base=r->whence==0?0:r->whence==1?(int64_t)pos:r->whence==2?(int64_t)nodes[f].size:-1;
        if(base<0||r->offset < -base || r->offset > (int64_t)(FILE_CAP-1)-base){r->status=MOS_FE_INVAL;return;}
        sdk_handles[h].pos=(unsigned)(base+r->offset);return;
    }
    case MOS_FS_GET:{
        if(!(flags&MOS_FS_READ)){r->status=MOS_FE_BADF;return;}
        if(r->count>MOS_FS_CHUNK){r->status=MOS_FE_INVAL;return;}
        unsigned n=pos>=nodes[f].size?0:nodes[f].size-pos;
        if(n>r->count)n=r->count;
        for(unsigned i=0;i<n;i++)r->data[i]=(unsigned char)contents(f)[pos+i];
        sdk_handles[h].pos=pos+n;r->result=n;return;
    }
    case MOS_FS_PUT:{
        if(!(flags&MOS_FS_WRITE)){r->status=MOS_FE_BADF;return;}
        if(r->count>MOS_FS_CHUNK){r->status=MOS_FE_INVAL;return;}
        if(flags&MOS_FS_APPEND)pos=nodes[f].size;
        if(!r->count)return;
        unsigned n=r->count;if(n>FILE_CAP-1-pos)n=FILE_CAP-1-pos;
        if(!n){r->status=MOS_FE_NOSPC;return;}
        if(!ensure_extent(f,pos+n)){r->status=MOS_FE_NOSPC;return;}
        for(unsigned i=nodes[f].size;i<pos;i++)contents(f)[i]=0;
        if(pos>nodes[f].size || (flags&MOS_FS_BINARY))nodes[f].binary=1;
        for(unsigned i=0;i<n;i++){
            unsigned c=r->data[i];contents(f)[pos+i]=(char)c;
            if(c!='\n'&&c!='\t'&&(c<32||c>126))nodes[f].binary=1;
        }
        sdk_handles[h].pos=pos+n;if(pos+n>nodes[f].size)nodes[f].size=pos+n;
        contents(f)[nodes[f].size]=0;dirty=true;r->result=n;
        if(n<r->count)r->status=MOS_FE_NOSPC;
        return;
    }
    default:r->status=MOS_FE_INVAL;return;
    }
}
microkit_msginfo protected(microkit_channel channel,microkit_msginfo msg)
{
    (void)msg;
    if(channel!=MOS_FS_SERVER_CHANNEL||!sdk_fs_server_vaddr)return microkit_msginfo_new(1,0);
    sdk_fs_dispatch((mos_fs_request_t*)sdk_fs_server_vaddr);
    return microkit_msginfo_new(0,0);
}
void init(void)
{
    /* A real reboot naturally zeros BSS; resetting here also enables host tests. */
    zero_bytes(&live_state, sizeof(live_state));
    zero_bytes(&headers, sizeof(headers));
    zero_bytes(&handles, sizeof(handles));
    zero_bytes(sdk_handles,sizeof sdk_handles);
    dirty = false;
    disk_available = true;
    fs_ready = false;
    active_slot = -1;
    generation = 0;
    block_seq = 0;
    handled_block_seq = 0;
    last_request = 0;
    phase = BOOT_HEADER_0;
    microkit_dbg_puts("[FS] MicroFS service starting, looking for saved snapshots\n");
    send_sector(BLOCK_READ, DISK_BASE, 0);
}
void notified(microkit_channel channel)
{
    if (channel == CH_TERMINAL) service_pending_terminal();
    else if (channel == CH_BLOCK) on_block_response();
}
