/* MLD: bounded AArch64 ELF64 ET_REL static linker, no dynamic linking or TLS. */
#include "mld.h"
#include "app_utils.h"
#include "mld_template.h"
#define NS 64u
#define NG 128u
#define SYM 24u
#define RELA 24u
#define SHT_PROGBITS 1u
#define SHT_SYMTAB 2u
#define SHT_STRTAB 3u
#define SHT_RELA 4u
#define SHT_NOBITS 8u
#define SHF_WRITE 1u
#define SHF_ALLOC 2u
#define SHF_EXEC 4u
#define SHF_MERGE 16u
#define SHF_STRINGS 32u
#define SHF_INFO_LINK 64u
#define SHF_LINK_ORDER 128u
#define SHF_EXCLUDE 0x80000000u
#define SHN_ABS 0xfff1u
static uint16_t r16(const uint8_t *p){return (uint16_t)(p[0]|p[1]<<8);}
static uint32_t r32(const uint8_t *p){return (uint32_t)r16(p)|((uint32_t)r16(p+2)<<16);}
static uint64_t r64(const uint8_t *p){return r32(p)|((uint64_t)r32(p+4)<<32);}
static void w32(uint8_t *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(8*i));}
static void w64(uint8_t *p,uint64_t x){w32(p,(uint32_t)x);w32(p+4,(uint32_t)(x>>32));}
static bool range(uint64_t a,uint64_t n,uint64_t lim){return a<=lim&&n<=lim-a;}
static bool power(uint64_t a){return a&&!(a&(a-1));}
typedef struct {uint32_t type,link,info,addr,output,size;uint64_t flags,off,align,ent;bool placed;} section_t;
typedef struct {const uint8_t *p;unsigned n,ns,symtab;section_t s[NS];} object_t;
static object_t objs[MLD_MAX_OBJECTS];
static struct {const char *name;uint32_t addr;bool function;} globals[NG];
static unsigned ng,code_used,data_used;
static const char *err;
static bool bad(const char *s){err=s;return false;}
static const char *string_at(const object_t *o,unsigned sec,uint32_t off){
    if(sec>=o->ns||o->s[sec].type!=SHT_STRTAB||off>=o->s[sec].size)return 0;
    const char *p=(const char*)o->p+o->s[sec].off+off;
    for(unsigned j=off;j<o->s[sec].size;j++)if(!p[j-off])return p;
    return 0;
}
static bool parse(object_t *o,mld_object_t in,uint8_t *out){
    o->p=in.bytes;o->n=in.size;o->symtab=0;
    const uint8_t *p=o->p;
    if(!p||o->n<64||o->n>MLD_MAX_INPUT||r32(p)!=0x464c457f||p[4]!=2||p[5]!=1||p[6]!=1||p[7]!=0||r16(p+16)!=1||r16(p+18)!=183||r32(p+20)!=1||r64(p+24)||r64(p+32)||r32(p+48)||r16(p+52)!=64||r16(p+56)||r16(p+58)!=64)return bad("expected little-endian AArch64 ELF64 ET_REL");
    uint64_t so=r64(p+40);o->ns=r16(p+60);
    if(o->ns<2||o->ns>NS||!range(so,64ull*o->ns,o->n)||r16(p+62)>=o->ns)return bad("invalid section table");
    for(unsigned i=0;i<o->ns;i++){
        const uint8_t *h=p+so+64*i;section_t *s=&o->s[i];
        uint64_t sz=r64(h+32);if(sz>MLD_MAX_INPUT)return bad("section too large");
        *s=(section_t){.type=r32(h+4),.flags=r64(h+8),.off=r64(h+24),.size=(uint32_t)sz,.link=r32(h+40),.info=r32(h+44),.align=r64(h+48),.ent=r64(h+56)};
        if(s->type!=SHT_NOBITS&&!range(s->off,sz,o->n))return bad("truncated section");
        if(s->type==SHT_SYMTAB){if(o->symtab||s->ent!=SYM||sz%SYM||!sz||s->link>=o->ns)return bad("invalid symbol table");o->symtab=i;}
        if(!(s->flags&SHF_ALLOC))continue;
        if(i==0||(s->flags&~(uint64_t)(SHF_ALLOC|SHF_WRITE|SHF_EXEC|SHF_MERGE|SHF_STRINGS))||((s->flags&SHF_WRITE)&&(s->flags&SHF_EXEC))||(s->type!=SHT_PROGBITS&&s->type!=SHT_NOBITS)||(s->type==SHT_NOBITS&&!(s->flags&SHF_WRITE)))return bad("unsupported allocated section (TLS/GOT/constructors unsupported)");
        unsigned align=s->align?(unsigned)s->align:1;
        if(s->align>16||!power(align)||((s->flags&SHF_EXEC)&&(align<4||sz%4)))return bad("unsupported section alignment");
        bool rw=(s->flags&SHF_WRITE)!=0;unsigned *used=rw?&data_used:&code_used;
        unsigned pos=(*used+align-1)&~(align-1),limit=rw?MLD_DATA_CAP:MLD_CODE_CAP;
        if(!range(pos,sz,limit))return bad(rw?"writable module arena full":"code/rodata module arena full");
        s->addr=(rw?MLD_DATA_ADDR:SDK2_CODE_BASE+MLD_CODE_OFF)+pos;
        s->output=(rw?MLD_DATA_OFF:MLD_CODE_OFF)+pos;s->placed=true;*used=pos+s->size;
        for(unsigned j=0;j<s->size;j++)out[s->output+j]=s->type==SHT_NOBITS?0:p[s->off+j];
    }
    if(!o->symtab||o->s[o->s[o->symtab].link].type!=SHT_STRTAB)return bad("missing symbol/string table");
    return true;
}
static const uint8_t *symbol(const object_t *o,unsigned idx){const section_t *s=&o->s[o->symtab];return idx<s->size/SYM?o->p+s->off+idx*SYM:0;}
static const char *symname(const object_t *o,const uint8_t *sym){return string_at(o,o->s[o->symtab].link,r32(sym));}
static bool defined(const object_t *o,const uint8_t *sym,uint32_t *addr){
    unsigned ndx=r16(sym+6);uint64_t val=r64(sym+8),sz=r64(sym+16);
    if(!ndx||ndx>=o->ns||!o->s[ndx].placed||!range(val,sz,o->s[ndx].size))return bad("symbol outside supported allocated section");
    *addr=o->s[ndx].addr+(uint32_t)val;return true;
}
static int find(const char *name){for(unsigned i=0;i<ng;i++)if(str_eq(globals[i].name,name))return (int)i;return -1;}
static bool collect(const object_t *o){
    for(unsigned i=1;i<o->s[o->symtab].size/SYM;i++){
        const uint8_t *s=symbol(o,i);unsigned bind=s[4]>>4,ndx=r16(s+6),typ=s[4]&15;
        if(bind==0)continue;
        if(bind!=1)return bad("weak/other symbol binding unsupported");
        const char *name=symname(o,s);if(!name||!*name)return bad("invalid global name");
        if(!ndx)continue;
        uint32_t addr;if(!defined(o,s,&addr))return false;
        if(find(name)>=0)return bad("duplicate symbol or reserved SDK export");
        if(ng==NG)return bad("global symbol table full");
        globals[ng].name=name;globals[ng].addr=addr;
        globals[ng++].function=typ==2&&(o->s[ndx].flags&SHF_EXEC)&&r64(s+16)>=4&&!(addr&3);
    }return true;
}
static bool resolve(const object_t *o,unsigned idx,uint32_t *addr){
    const uint8_t *s=symbol(o,idx);if(!s||!idx)return bad("invalid relocation symbol");
    if(r16(s+6))return defined(o,s,addr);
    const char *name=symname(o,s);int g=name?find(name):-1;
    if(g<0)return bad("undefined symbol (not in modules or SDK exports)");
    *addr=globals[g].addr;return true;
}
static bool fits(int64_t v,unsigned bits){return v>=-(1ll<<(bits-1))&&v<(1ll<<(bits-1));}
static bool reloc(uint8_t *out,const section_t *s,uint64_t off,unsigned type,uint32_t symbol_addr,int64_t add){
    if(add<-(1ll<<30)||add>(1ll<<30))return bad("relocation addend out of range");
    int64_t a=(int64_t)symbol_addr+add,p=(int64_t)s->addr+(int64_t)off,d=a-p;
    unsigned bytes=type==257?8:4;
    if(!range(off,bytes,s->size)||a<0||a>UINT32_MAX)return bad("relocation outside section/address range");
    uint8_t *q=out+s->output+off;
    if(type==257){w64(q,(uint64_t)a);return true;}
    if(type==261){if(!fits(d,32))return bad("PREL32 overflow");w32(q,(uint32_t)d);return true;}
    if(!(s->flags&SHF_EXEC)||(p&3))return bad("instruction relocation outside aligned executable section");
    uint32_t w=r32(q);
    if(type==282||type==283){
        if((w&0xfc000000u)!=(type==283?0x94000000u:0x14000000u)||(d&3)||!fits(d/4,26))return bad("branch relocation opcode/range");
        w=(w&0xfc000000u)|((uint32_t)(d/4)&0x03ffffffu);
    }else if(type==275||type==274){
        if((w&0x9f000000u)!=(type==275?0x90000000u:0x10000000u))return bad("ADR relocation opcode");
        if(type==275)d=((a&~4095ll)-(p&~4095ll))/4096;
        if(!fits(d,21))return bad("ADR relocation overflow");
        uint32_t u=(uint32_t)d&0x1fffffu;w=(w&~0x60ffffe0u)|((u&3)<<29)|((u>>2)<<5);
    }else if(type==277){
        if((w&0x7fc00000u)!=0x11000000u)return bad("ADD relocation opcode");
        w=(w&~0x003ffc00u)|(((uint32_t)a&4095u)<<10);
    }else if(type==278||type==284||type==285||type==286||type==299){
        unsigned scale=type==278?0:type==284?1:type==285?2:type==286?3:4;
        if((w&0x3b000000u)!=0x39000000u||((uint32_t)a&((1u<<scale)-1)))return bad("load/store relocation opcode/alignment");
        if(scale<4&&((w>>30)&3)!=scale)return bad("load/store relocation width");
        if(scale==4&&((w&0x04800000u)!=0x04800000u))return bad("128-bit load/store relocation width");
        w=(w&~0x003ffc00u)|((((uint32_t)a&4095u)>>scale)<<10);
    }else return bad("unsupported AArch64 relocation");
    w32(q,w);return true;
}
static bool apply(const object_t *o,uint8_t *out){
    for(unsigned i=1;i<o->ns;i++){
        const section_t *s=&o->s[i];
        if(s->type==9)return bad("REL relocations unsupported; use RELA");
        if(s->type!=SHT_RELA)continue;
        if(s->ent!=RELA||s->size%RELA||s->link!=o->symtab||!s->info||s->info>=o->ns)return bad("invalid relocation table");
        const section_t *dst=&o->s[s->info];if(!dst->placed)return bad("relocation target not allocated (strip debug/unwind)");
        for(unsigned j=0;j<s->size;j+=RELA){
            const uint8_t *r=o->p+s->off+j;uint64_t info=r64(r+8);uint32_t addr;
            if(!resolve(o,(unsigned)(info>>32),&addr)||!reloc(out,dst,r64(r),(unsigned)info,addr,(int64_t)r64(r+16)))return false;
        }
    }return true;
}
unsigned mld_link(const mld_object_t *input,unsigned count,uint8_t *out,char *error,unsigned cap){
    err=0;ng=0;code_used=16;data_used=0;
    if(!input||!out||!count||count>MLD_MAX_OBJECTS){bad("expected 1..4 modules");goto fail;}
    for(unsigned i=0;i<sizeof mld_template;i++)out[i]=mld_template[i];
    for(unsigned i=0;i<sizeof mld_exports/sizeof mld_exports[0];i++){
        globals[ng].name=mld_exports[i].name;globals[ng].addr=mld_exports[i].addr;globals[ng++].function=true;
    }
    for(unsigned i=0;i<count;i++)if(!parse(&objs[i],input[i],out)||!collect(&objs[i]))goto fail;
    int main_sym=find("main");
    if(main_sym<0||!globals[main_sym].function){bad("missing executable main function");goto fail;}
    for(unsigned i=0;i<count;i++)if(!apply(&objs[i],out))goto fail;
    int64_t delta=(int64_t)globals[main_sym].addr-(SDK2_CODE_BASE+MLD_CODE_OFF);
    if((delta&3)||!fits(delta/4,26)){bad("main branch out of range");goto fail;}
    w32(out+MLD_CODE_OFF,0x14000000u|((uint32_t)(delta/4)&0x03ffffffu));
    if(!trusted_elf_valid(out,sizeof mld_template)){bad("internal executable layout invalid");goto fail;}
    if(cap)error[0]=0;
    return sizeof mld_template;
fail:
    str_copy(error,cap,"ld: ");str_append(error,cap,err?err:"link failed");str_append(error,cap,"\n");return 0;
}
