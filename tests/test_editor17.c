#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "editor.h"
#include "ring.h"
static editor_doc_t d;
static ring_t ring;
static void start(const char *s){ed_open(&d,s,strlen(s),false);d.cursor=d.len;}
int main(void){
 start("for i in range(3): # loop");assert(ed_newline(&d,true,true));assert(!strcmp(d.text,"for i in range(3): # loop\n    "));
 start("    print(i)");assert(ed_newline(&d,true,true));assert(!strcmp(d.text,"    print(i)\n    "));ed_backspace(&d,true);assert(!strcmp(d.text,"    print(i)\n"));
 start("if x: # :");assert(ed_newline(&d,true,true));assert(d.text[d.len-1]==' ');
 start("print('a:') # :");assert(ed_newline(&d,true,true));assert(d.text[d.len-1]=='\n');
 start("# just a comment:");assert(ed_newline(&d,true,true));assert(d.text[d.len-1]=='\n');
 start("    if x:");assert(ed_newline(&d,true,true));assert(!strcmp(d.text,"    if x:\n        "));
 ed_dedent(&d);assert(!strcmp(d.text,"    if x:\n    "));
 start("for i in range(3):");assert(ed_newline(&d,false,true));assert(d.text[d.len-1]=='\n');
 start("    print(1)");ed_dedent(&d);assert(!strcmp(d.text,"print(1)"));assert(d.cursor==8);
 static char longbuf[FS_EDIT_CAP];memset(longbuf,'a',sizeof(longbuf)-2);longbuf[sizeof(longbuf)-3]=':';
 start(longbuf);unsigned old=d.len;assert(!ed_newline(&d,true,true));assert(d.len==old&&d.text[old]==0);
 for(unsigned i=0;i<RING_CAPACITY;i++){assert(ring_push(&ring,(uint8_t)i));}assert(!ring_push(&ring,0));assert(ring.dropped==1);
 for(unsigned i=0;i<RING_CAPACITY;i++){uint8_t b;assert(ring_pop(&ring,&b));assert(b==(uint8_t)i);}
 puts("PASS: Python indentation, comments/quotes, smart backspace, dedent, capacity and 32 KiB UART ring");
}
