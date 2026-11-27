#include <microkit.h>
#include "python_protocol.h"
uintptr_t python_mailbox_vaddr = 0;
static python_mailbox_t *active;
static size_t used;
static void capture(const char *s, size_t n) {
    for (size_t i=0; i<n; i++) {
        unsigned char c=(unsigned char)s[i];
        if (c=='\r') continue;
        if (used+1>=PY_OUTPUT_CAP) {active->truncated=1; continue;}
        /* Do not permit scripts to emit terminal escape sequences. */
        active->output[used++]=(c=='\n'||c=='\t'||(c>=32&&c<=126))?(char)c:'?';
    }
    active->output[used]=0;
}
void init(void) { microkit_dbg_puts("[PYTHON] MicroPython worker ready\n"); }
void notified(microkit_channel ch) {
    if(ch!=0) return;
    python_mailbox_t *m=(python_mailbox_t*)python_mailbox_vaddr;
    uint32_t seq=__atomic_load_n(&m->request_seq,__ATOMIC_ACQUIRE);
    if(seq==__atomic_load_n(&m->response_seq,__ATOMIC_RELAXED)) return;
    active=m; used=0; m->output[0]=0; m->truncated=0;
    m->status=PY_BAD_REQUEST;
    if(m->source_length<PY_SOURCE_CAP && m->source[m->source_length]==0 &&
       m->path[PY_PATH_CAP-1]==0 && m->check_only<=1u) {
        m->status=mos_python_execute(m->source,m->source_length,m->path,m->check_only!=0,capture)==0?PY_OK:PY_ERROR;
    }
    active=0;
    __atomic_store_n(&m->response_seq,seq,__ATOMIC_RELEASE);
    microkit_notify(0);
}
