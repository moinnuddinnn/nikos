#include "mcc.h"
#include "app_utils.h"
#include "mcc_template.h"
/* A deliberately small recursive-descent compiler; emits A64 directly. */
enum { ID=256, NUM, STR, EQ, NE, LE, GE, INC, DEC, AND, OR };
#define MAXWORDS ((TRUSTED_LEGACY_MAX-128)/4)
static struct { const char *p; unsigned line,tline,tok,val,n,depth,nvars,nfail,nret,slots,nfunc; char text[128], vars[32][32]; unsigned base[32], count[32]; bool array[32]; struct {char name[32]; unsigned target, arity;} funcs[8]; uint32_t code[MAXWORDS]; unsigned fail[MAXWORDS],ret[MAXWORDS]; const char *err; unsigned errline; bool linked; unsigned headers; } c;
static void bad(const char *s){if(!c.err){c.err=s;c.errline=c.tline;}}
static bool alpha(char x){return (x>='a'&&x<='z')||(x>='A'&&x<='Z')||x=='_';}
static bool digit(char x){return x>='0'&&x<='9';}
static void next(void){
 for(;;){char x=*c.p;if(x==' '||x=='\t'||x=='\r'||x=='\n'){if(x=='\n')c.line++;c.p++;continue;}
 if(x=='/'&&c.p[1]=='/'){while(*c.p&&*c.p!='\n')c.p++;continue;}
 if(x=='/'&&c.p[1]=='*'){c.p+=2;while(*c.p&&!(c.p[0]=='*'&&c.p[1]=='/')){if(*c.p++=='\n')c.line++;}if(!*c.p){bad("unterminated comment");break;}c.p+=2;continue;}break;}
 c.tline=c.line;c.text[0]=0;char x=*c.p;if(!x){c.tok=0;return;}c.p++;c.tok=(unsigned char)x;
 if(alpha(x)){unsigned n=0;c.p--;while(alpha(*c.p)||digit(*c.p)){if(n<127)c.text[n++]=*c.p;else bad("identifier too long");c.p++;}c.text[n]=0;c.tok=ID;}
 else if(digit(x)){c.p--;c.val=0;while(digit(*c.p)){unsigned d=(unsigned)(*c.p++-'0');if(c.val>(2147483647u-d)/10u)bad("integer literal too large");else c.val=c.val*10+d;}c.tok=NUM;}
 else if(x=='\''){
  unsigned char y=(unsigned char)*c.p;
  if(!y||y=='\n'||y=='\r'||y=='\''){bad("invalid character literal");return;}
  c.p++;if(y=='\\'){y=(unsigned char)*c.p;if(!y){bad("unfinished escape");return;}c.p++;if(y=='n')y='\n';else if(y=='t')y='\t';else if(y=='r')y='\r';else if(y=='0')y=0;else if(y!='\\'&&y!='\''&&y!='"')bad("unsupported character escape");}
  if(*c.p!='\'')bad("expected single ASCII character");else c.p++;
  if(y>127)bad("expected ASCII character");
  c.val=y;c.tok=NUM;
 }
 else if(x=='"'){unsigned n=0;while(*c.p&&*c.p!='"'&&*c.p!='\n'){char y=*c.p++;if(y=='\\'){if(!*c.p){bad("unfinished escape");break;}y=*c.p++;if(y=='n')y='\n';else if(y=='t')y='\t';else if(y!='\\'&&y!='"')bad("unsupported escape");}if(n<127)c.text[n++]=y;else bad("string too long");}if(*c.p=='"')c.p++;else bad("unterminated string");c.text[n]=0;c.tok=STR;}
 else if((x=='='||x=='!'||x=='<'||x=='>')&&*c.p=='='){c.p++;c.tok=x=='='?EQ:x=='!'?NE:x=='<'?LE:GE;}
 else if((x=='&'||x=='|')&&*c.p==x){c.p++;c.tok=x=='&'?AND:OR;}
 else if((x=='+'||x=='-')&&*c.p==x){c.p++;c.tok=x=='+'?INC:DEC;}
}
static bool take(unsigned t){if(c.tok!=t)return false;next();return true;}
static bool word(const char *s){return c.tok==ID&&str_eq(c.text,s);}
static bool kw(const char *s){if(!word(s))return false;next();return true;}
static void expect(unsigned t){if(!take(t))bad("unexpected token");}
static void emit(uint32_t w){if(c.n>=MAXWORDS){bad("native code exceeds 1920 bytes");return;}c.code[c.n++]=w;}
static unsigned jump(uint32_t w){unsigned a=c.n;emit(w);return a;}
static void patch(unsigned a,unsigned target){if(a>=c.n||c.err)return;uint32_t d=(uint32_t)((int)target-(int)a);if((c.code[a]&0xff000000u)==0x54000000u)c.code[a]|=(d&0x7ffffu)<<5;else c.code[a]|=d&0x3ffffffu;}
static void failjump(unsigned cond){if(c.nfail<MAXWORDS)c.fail[c.nfail++]=jump(0x54000000u|cond);}
static void constant(unsigned reg,uint32_t v){emit(0x52800000u|((v&65535u)<<5)|reg);if(v>>16)emit(0x72a00000u|((v>>16)<<5)|reg);}
/* Nonrecursive helper functions and arrays use disjoint, bounded scratch slots.
 * The wrapper supplies 640 words; words 512..639 are compiler locals. */
static unsigned var(bool declare){
 if(c.tok!=ID){bad("expected integer variable");return 0;}
 unsigned i=0;while(i<c.nvars&&!str_eq(c.vars[i],c.text))i++;
 if(declare){for(unsigned f=0;f<c.nfunc;f++)if(str_eq(c.funcs[f].name,c.text)){bad("local shadows helper name");return 0;}if(i!=c.nvars||i>=32||c.slots>=128||str_length(c.text)>=32){bad("duplicate or too many variables");return 0;}
  str_copy(c.vars[c.nvars++],32,c.text);c.base[i]=512+c.slots++;c.count[i]=1;c.array[i]=false;
 }else if(i==c.nvars){bad("unknown variable");return 0;}next();return i;
}
static void load_slot(unsigned slot){emit(0xb9400020u|(slot<<10));}
static void store_slot(unsigned slot){emit(0xb9000020u|(slot<<10));}
static void load(unsigned i){load_slot(c.base[i]);}
static void store(unsigned i){store_slot(c.base[i]);}
static void expr(unsigned level);
static void index_array(unsigned i){
 if(!c.array[i]){bad("index requires array");return;}
 expect('[');expr(0);expect(']');
 /* Unsigned comparison rejects negative indices too. */
 emit(0x7100001fu|(c.count[i]<<10));failjump(2);
 emit(0x11000009u|(c.base[i]<<10));
}
static unsigned find_func(void){for(unsigned i=0;i<c.nfunc;i++)if(word(c.funcs[i].name))return i;return 8;}

/* Calls a real linked SDK dispatch function through x2. Preserve MCC's
 * live caller-saved registers and maintain 16-byte stack alignment. */
static void sdk_call(unsigned op){
 emit(0xa9bf0be1);emit(0xa9bf43ef);emit(0xa9bf7ff1);
 constant(1,op);emit(0xd63f0040);
 emit(0xa8c17ff1);emit(0xa8c143ef);emit(0xa8c10be1);
}
static unsigned sdk_op(void){
 if(c.headers&1u){if(word("abs"))return 1;if(word("rand"))return 2;}
 if(c.headers&2u){if(word("toupper"))return 4;if(word("tolower"))return 5;if(word("isdigit"))return 6;if(word("isalpha"))return 7;}
 if((c.headers&4u)&&word("mos_argument"))return 8;
 if((c.headers&8u)&&word("time"))return 9;
 return 0;
}
static void primary(void){
 if(c.err)return;
 if(++c.depth>32){bad("expression nesting limit");c.depth--;return;}
 if(take('(')){expr(0);expect(')');}
 else if(take('-')){primary();emit(0x4b0003e0);}
 else if(take('!')){primary();emit(0x7100001f);emit(0x1a9f17e0);}
 else if(c.tok==NUM){constant(0,c.val);next();}
 else if(c.tok==ID){
  unsigned op=c.linked?sdk_op():0, f=find_func();
  if(op){next();expect('(');if(op==2||op==8)constant(0,0);else if(op==9){if(!kw("NULL"))bad("time requires NULL");constant(0,0);}else expr(0);expect(')');sdk_call(op);}
  else if(f<8){next();expect('(');if(c.funcs[f].arity)expr(0);
   if(c.funcs[f].arity==2){expect(',');emit(0xf81f0fe0);expr(0);emit(0x2a0003ea);emit(0xf84107e9);emit(0x2a0903e0);}
   expect(')');patch(jump(0x94000000),c.funcs[f].target);}
  else {unsigned i=var(false);if(!c.err){if(c.array[i]){index_array(i);emit(0xb8695820);}else load(i);}}
 }else bad("expected integer expression");c.depth--;
}
static unsigned prec(unsigned t){if(t==OR)return 1;if(t==AND)return 2;if(t==EQ||t==NE)return 3;if(t=='<'||t=='>'||t==LE||t==GE)return 4;if(t=='+'||t=='-')return 5;if(t=='*'||t=='/'||t=='%')return 6;return 0;}
static void expr(unsigned level){primary();while(!c.err&&prec(c.tok)>level){unsigned op=c.tok,p=prec(op);next();
 if(op==AND||op==OR){emit(0x7100001f);unsigned skip=jump(0x54000000u|(op==OR?1u:0u));expr(p);emit(0x7100001f);emit(0x1a9f07e0);unsigned done=jump(0x14000000);patch(skip,c.n);constant(0,op==OR);patch(done,c.n);continue;}
 emit(0xf81f0fe0);expr(p);emit(0xf84107e9);switch(op){case '+':emit(0x0b000120);break;case '-':emit(0x4b000120);break;case '*':emit(0x1b007d20);break;case '/':emit(0x7100001f);failjump(0);emit(0x1ac00d20);break;case '%':emit(0x7100001f);failjump(0);emit(0x1ac00d2a);emit(0x1b00a540);break;default:emit(0x6b00013f);emit(op==EQ?0x1a9f17e0:op==NE?0x1a9f07e0:op=='<'?0x1a9fa7e0:op=='>'?0x1a9fd7e0:op==LE?0x1a9fc7e0:0x1a9fb7e0);break;}}}
static void assignment(bool decl){
 unsigned i=var(decl);if(c.err)return;
 if(decl&&take('[')){
  if(c.tok!=NUM||!c.val||c.val>32||c.slots+c.val-1>128){bad("array length must be 1..32; local storage limit 128 integers");return;}
  unsigned n=c.val;next();expect(']');c.array[i]=true;c.count[i]=n;c.slots+=n-1;
  if(take('=')){expect('{');unsigned j=0;while(!c.err&&c.tok!='}'){
   if(j==n){bad("too many array initializers");break;}expr(0);store_slot(c.base[i]+j++);if(!take(','))break;
  }expect('}');if(j<n){constant(0,0);while(j<n)store_slot(c.base[i]+j++);}}
  else {constant(0,0);for(unsigned j=0;j<n;j++)store_slot(c.base[i]+j);}
  return;
 }
 if(!decl&&c.array[i]){
  index_array(i);expect('=');emit(0xf81f0fe9);expr(0);emit(0xf84107e9);emit(0xb8295820);return;
 }
 if(take('=')){expr(0);store(i);}
 else if(!decl&&(c.tok==INC||c.tok==DEC)){unsigned t=c.tok;next();load(i);emit(t==INC?0x11000400:0x51000400);store(i);}
 else if(decl){constant(0,0);store(i);}else bad("expected assignment or ++/--");
}
static void output(unsigned type){emit(0x7104021f);failjump(2);constant(9,type);emit(0xb8305829);emit(0x11000610);emit(0xb8305820);emit(0x11000610);}
static void chars(const char *s){while(*s&&!c.err){constant(0,(unsigned char)*s++);output(2);}}
static void statement(void){if(c.err)return;
 if(++c.depth>32){bad("statement nesting limit");c.depth--;return;}
 if(take('{')){unsigned scope=c.nvars;while(!c.err&&c.tok&&c.tok!='}')statement();expect('}');c.nvars=scope;}
 else if(kw("int")){assignment(true);expect(';');}
 else if(kw("return")){expr(0);expect(';');if(c.nret<MAXWORDS)c.ret[c.nret++]=jump(0x14000000);}
 else if(kw("for")){unsigned scope=c.nvars;expect('(');bool decl=kw("int");assignment(decl);expect(';');unsigned test=c.n;expr(0);emit(0x7100001f);unsigned done=jump(0x54000000);expect(';');unsigned body=jump(0x14000000);unsigned step=c.n;assignment(false);expect(')');patch(jump(0x14000000),test);patch(body,c.n);emit(0x71000631);failjump(0);statement();patch(jump(0x14000000),step);patch(done,c.n);c.nvars=scope;}
 else if(kw("while")){expect('(');unsigned test=c.n;expr(0);expect(')');emit(0x7100001f);unsigned done=jump(0x54000000);emit(0x71000631);failjump(0);statement();patch(jump(0x14000000),test);patch(done,c.n);}
 else if(kw("if")){expect('(');expr(0);expect(')');emit(0x7100001f);unsigned no=jump(0x54000000);statement();if(kw("else")){unsigned end=jump(0x14000000);patch(no,c.n);statement();patch(end,c.n);}else patch(no,c.n);}
 else if(c.linked&&(c.headers&1u)&&kw("srand")){expect('(');expr(0);expect(')');expect(';');sdk_call(3);}
 else if(kw("puts")){expect('(');if(c.tok!=STR)bad("puts requires string literal");else{chars(c.text);constant(0,10);output(2);next();}expect(')');expect(';');}
 else if(kw("printf")){expect('(');if(c.tok!=STR)bad("printf requires a literal format");else if(str_eq(c.text,"%d\n")){next();expect(',');expr(0);output(1);}else{for(unsigned i=0;c.text[i];i++)if(c.text[i]=='%')bad("unsupported printf format");chars(c.text);next();}expect(')');expect(';');}
 else if(take(';')){}else if(find_func()<8){primary();expect(';');}else if(c.tok==ID){assignment(false);expect(';');}else bad("unsupported statement");
 c.depth--;}
static void wr(uint8_t *e,unsigned off,uint32_t v){for(unsigned i=0;i<4;i++)e[off+i]=(uint8_t)(v>>(8*i));}
static unsigned compile(const char *src,uint8_t *out,char *error,unsigned cap,bool allow_sdk){
 c.p=src;c.line=c.tline=1;c.n=c.depth=c.nvars=c.nfail=c.nret=c.slots=c.nfunc=0;c.err=0;c.linked=false;c.headers=0;next();
 while(c.tok=='#'&&!c.err){
    const char *p=c.p;while(*p==' '||*p=='\t')p++;
    const char *names[]={"include <stdio.h>","include <stdlib.h>","include <ctype.h>","include <microos.h>","include <time.h>"};
    unsigned i;for(i=0;i<5;i++){const char *s=names[i],*q=p;while(*s&&*q==*s){q++;s++;}if(*s)continue;while(*q==' '||*q=='\t'||*q=='\r')q++;if(*q&&*q!='\n')continue;p=q;break;}
    if(i==5||(!allow_sdk&&i!=0)){bad("unsupported include header");break;}
    if(i){c.linked=true;c.headers|=1u<<(i-1);}
    c.p=p;next();
 }
 if(!kw("int"))bad("expected int function or main");
 bool save_lr=c.linked||!word("main");
 if(save_lr)emit(0xf81f0ffe);
 emit(0x910003ef);constant(16,2);constant(17,4096);
 unsigned skip=0;if(!word("main"))skip=jump(0x14000000);
 /* Only previously defined helpers are callable: no recursion or forward calls.
  * Each helper saves its incoming LR before any nested call. */
 while(!c.err&&!word("main")){
  if(c.tok!=ID||c.nfunc>=8||str_length(c.text)>=32||find_func()<8||sdk_op()||word("printf")||word("puts")||word("srand")){bad("invalid or duplicate helper name; max 8 helpers");break;}
  unsigned f=c.nfunc;str_copy(c.funcs[f].name,32,c.text);next();expect('(');c.nvars=0;c.nret=0;
  c.funcs[f].target=c.n;c.funcs[f].arity=0;emit(0xf81f0ffe);
  if(kw("int")){unsigned v=var(true);store(v);c.funcs[f].arity=1;
   if(take(',')){if(!kw("int"))bad("expected int parameter");v=var(true);emit(0x2a0a03e0);store(v);c.funcs[f].arity=2;}
  }else if(word("void"))next();
  expect(')');if(c.tok!='{')bad("expected helper body");statement();constant(0,0);
  unsigned end=c.n;emit(0xf84107fe);emit(0xd65f03c0);
  for(unsigned j=0;j<c.nret;j++)patch(c.ret[j],end);
  c.nfunc++;c.nvars=0;c.nret=0;if(!kw("int"))bad("expected next int function or main");
 }
 if(skip)patch(skip,c.n);
 if(!kw("main"))bad("expected int main(void)");
 expect('(');if(word("void"))next();expect(')');if(c.tok!='{')bad("expected main body");
 statement();if(c.tok)bad("extra tokens after main");constant(0,0);unsigned end=c.n;emit(0xb9000030);if(save_lr)emit(0xf84107fe);emit(0xd65f03c0);unsigned failure=c.n;emit(0x910001ff);constant(9,1);emit(0xb9000429);constant(0,1);emit(0xb9000030);if(save_lr)emit(0xf84107fe);emit(0xd65f03c0);
 if(!c.err){for(unsigned i=0;i<c.nret;i++)patch(c.ret[i],end);for(unsigned i=0;i<c.nfail;i++)patch(c.fail[i],failure);}
 if(c.err){str_copy(error,cap,"cc: line ");append_u64(error,cap,c.errline);str_append(error,cap,": ");str_append(error,cap,c.err);str_append(error,cap,"\n");return 0;}
 if(c.linked){
    for(unsigned i=0;i<sizeof(mcc_template);i++)out[i]=mcc_template[i];
    for(unsigned i=0;i<c.n;i++)wr(out,MCC_LINK_SLOT+4*i,c.code[i]);
    return sizeof(mcc_template);
 }
 unsigned n=128+4*c.n;for(unsigned i=0;i<n;i++)out[i]=0;out[0]=127;out[1]='E';out[2]='L';out[3]='F';out[4]=2;out[5]=1;out[6]=1;wr(out,16,0x00b70003);wr(out,20,1);wr(out,24,128);wr(out,32,64);wr(out,52,0x00380040);wr(out,56,1);wr(out,64,1);wr(out,68,5);wr(out,96,n);wr(out,104,n);wr(out,112,16);wr(out,120,0x3831434d);for(unsigned i=0;i<c.n;i++)wr(out,128+4*i,c.code[i]);return n;
}

unsigned mcc_compile(const char *src,uint8_t out[TRUSTED_LEGACY_MAX],char *error,unsigned cap){return compile(src,out,error,cap,false);}
unsigned mcc_compile_auto(const char *src,uint8_t out[TRUSTED_ELF_MAX],char *error,unsigned cap){return compile(src,out,error,cap,true);}
