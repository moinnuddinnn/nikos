/* Minimal MicroPython v1.26.1 embed port for a Microkit PD. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "py/runtime.h"
#include "py/compile.h"
#include "py/lexer.h"
#include "py/gc.h"
#include "py/stackctrl.h"
#include "py/mphal.h"
#include "shared/runtime/gchelper.h"
#include "python_protocol.h"
static _Alignas(16) unsigned char heap[256*1024];
static void (*output)(const char *,size_t);
mp_uint_t mp_hal_stdout_tx_strn(const char *s,size_t n) {
    if(output) output(s,n);
    return n;
}
int mp_hal_stdin_rx_chr(void) { return 4; }
uintptr_t mp_hal_stdio_poll(uintptr_t flags) { (void)flags; return 0; }
void gc_collect(void) {
    gc_collect_start();
    gc_helper_collect_regs_and_stack();
    gc_collect_end();
}
void nlr_jump_fail(void *val) { (void)val; __builtin_trap(); for(;;){} }
void __fatal_error(const char *msg) { (void)msg; __builtin_trap(); for(;;){} }
void abort(void) { __builtin_trap(); for(;;){} }
int mos_python_execute(const char *src,size_t len,const char *path,bool check_only,void (*write)(const char *,size_t)) {
    volatile int status=0;
    output=write;
    mp_stack_ctrl_init();
    mp_stack_set_limit(48*1024);
    gc_init(heap,heap+sizeof(heap));
    mp_init();
    nlr_buf_t nlr;
    if(nlr_push(&nlr)==0) {
        mp_lexer_t *lexer=mp_lexer_new_from_str_len(qstr_from_str(path),src,len,0);
        qstr name=lexer->source_name;
        mp_parse_tree_t tree=mp_parse(lexer,MP_PARSE_FILE_INPUT);
        mp_obj_t function=mp_compile(&tree,name,false);
        if(!check_only)mp_call_function_0(function);
        nlr_pop();
    } else {
        status=1;
        mp_obj_print_exception(&mp_plat_print,(mp_obj_t)nlr.ret_val);
    }
    mp_deinit(); output=0;
    return status;
}
