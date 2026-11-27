#ifndef MOS_EDITOR_H
#define MOS_EDITOR_H
/* Terminal-independent document engine. ASCII, LF newlines, bounded buffer. */
#include <stdint.h>
#include <stdbool.h>
#include "fs_protocol.h"

typedef struct {
    char text[FS_EDIT_CAP];
    unsigned len, cursor, top, left;
    bool dirty;
} editor_doc_t;

static inline void ed_open(editor_doc_t *d,const char *s,unsigned n,bool fresh)
{
    d->len=n; d->cursor=d->top=d->left=0; d->dirty=fresh;
    for(unsigned i=0;i<n;i++)d->text[i]=s[i];
    d->text[n]=0;
}
static inline bool ed_insert(editor_doc_t *d,char c)
{
    if(d->len+1>=FS_EDIT_CAP)return false;
    for(unsigned i=d->len;i>d->cursor;i--)d->text[i]=d->text[i-1];
    d->text[d->cursor++]=c;d->text[++d->len]=0;d->dirty=true;return true;
}
static inline void ed_delete(editor_doc_t *d)
{
    if(d->cursor==d->len)return;
    for(unsigned i=d->cursor;i<d->len;i++)d->text[i]=d->text[i+1];
    --d->len;d->dirty=true;
}
static inline unsigned ed_start(const editor_doc_t *d,unsigned p)
{while(p && d->text[p-1]!='\n')--p;return p;}
static inline unsigned ed_end(const editor_doc_t *d,unsigned p)
{while(p<d->len && d->text[p]!='\n')++p;return p;}
static inline unsigned ed_row(const editor_doc_t *d)
{unsigned r=0;for(unsigned i=0;i<d->cursor;i++)if(d->text[i]=='\n')++r;return r;}
static inline void ed_vertical(editor_doc_t *d,bool down)
{
    unsigned start=ed_start(d,d->cursor),col=d->cursor-start,next;
    if(down){next=ed_end(d,d->cursor);if(next==d->len)return;++next;}
    else {if(!start)return;next=ed_start(d,start-1);}
    unsigned end=ed_end(d,next);
    d->cursor=next+(col<end-next?col:end-next);
}
/* Python indentation heuristic: copy leading whitespace; add one level
 * after a final colon outside single-line strings/comments. Not a parser. */
static inline bool ed_python_colon(const editor_doc_t *d,unsigned start,unsigned end)
{
    char quote=0,last=0; bool escaped=false;
    for(unsigned i=start;i<end;i++){
        char c=d->text[i];
        if(quote){
            if(escaped)escaped=false;
            else if(c=='\\')escaped=true;
            else if(c==quote){quote=0;last=c;}
        }else if(c=='#')break;
        else if(c=='\'' || c=='"'){quote=c;last=c;}
        else if(c!=' ' && c!='\t')last=c;
    }
    return !quote && last==':';
}
static inline bool ed_newline(editor_doc_t *d,bool autoindent,bool python)
{
    unsigned start=ed_start(d,d->cursor),indent=0,extra=0;
    if(autoindent){
        while(start+indent<d->cursor &&
              (d->text[start+indent]==' ' || d->text[start+indent]=='\t'))++indent;
        if(python && ed_python_colon(d,start,d->cursor))extra=4;
        /* Existing suffix indentation belongs to the new line already. */
        if(start+indent==d->cursor && d->cursor<d->len &&
           (d->text[d->cursor]==' ' || d->text[d->cursor]=='\t'))indent=extra=0;
    }
    if(d->len+1u+indent+extra>=FS_EDIT_CAP)return false;
    ed_insert(d,'\n');
    for(unsigned i=0;i<indent;i++)ed_insert(d,d->text[start+i]);
    for(unsigned i=0;i<extra;i++)ed_insert(d,' ');
    return true;
}
static inline void ed_backspace(editor_doc_t *d,bool smart)
{
    if(!d->cursor)return;
    unsigned start=ed_start(d,d->cursor),col=d->cursor-start,n=1;
    if(smart && col){
        bool spaces=true;
        for(unsigned i=start;i<d->cursor;i++)if(d->text[i]!=' ')spaces=false;
        if(spaces)n=1u+(col-1u)%4u;
    }
    while(n--){--d->cursor;ed_delete(d);}
}
static inline void ed_dedent(editor_doc_t *d)
{
    unsigned start=ed_start(d,d->cursor),n=0,old=d->cursor;
    while(n<4 && start+n<d->len && d->text[start+n]==' ')++n;
    if(!n && start<d->len && d->text[start]=='\t')n=1;
    d->cursor=start;
    for(unsigned i=0;i<n;i++)ed_delete(d);
    d->cursor=old-start>=n?old-n:start;
}
#endif
