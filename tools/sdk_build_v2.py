#!/usr/bin/env python3
"""Build Micro-OS ABI v2 ET_EXEC (fixed addresses, RX code + RW data)."""
import argparse, struct, subprocess, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BASE=0x040d0000; DATA=BASE+0x4000; ENTRY=256
SCRIPT='''ENTRY(program)
SECTIONS {
 . = 0x040d0100;
 .text : { KEEP(*(.text.entry)) *(.text .text.*) *(.rodata .rodata.*) }
 ASSERT(. <= 0x040d4000, "code too large")
 . = 0x040d4000;
 .data : { BYTE(0); . = ALIGN(16); *(.data .data.* .sdata .sdata.*) }
 .bss (NOLOAD) : { *(.bss .bss.* COMMON .sbss .sbss.*) }
 ASSERT(. <= 0x040d8000, "data too large")
 .unsupported : { *(.got .got.* .tdata .tdata.* .tbss .tbss.* .init_array* .fini_array* .preinit_array* .dynamic .dynsym .dynstr) }
 ASSERT(SIZEOF(.unsupported) == 0, "TLS, GOT, constructors and dynamic linking unsupported")
 /DISCARD/ : { *(.comment .note* .eh_frame* .llvm_addrsig .ARM.attributes) }
}
'''
def build(sources,cc='clang',ld='ld.lld',floating=False,archives=(),exports=(),symbols=None,upstream_include=None):
    with tempfile.TemporaryDirectory() as td:
        d=Path(td); script=d/'link.ld';script.write_text(SCRIPT)
        flags=['--target=aarch64-none-elf','-std=c17','-DMOS_SDK_ABI_VERSION=2u','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-fno-pic','-fno-pie','-fvisibility=hidden','-ffunction-sections','-fdata-sections','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-mgeneral-regs-only','-ffixed-x28','-Wall','-Wextra','-I'+str(ROOT/'sdk/include'),'-I'+str(ROOT/'src')]
        extra=[]
        if floating or archives:
            flags.remove('-mgeneral-regs-only');flags+=['-DMOS_SDK_FLOAT']
            extra.extend([ROOT/'sdk/lib/math_boot.c',ROOT/'sdk/lib/math_extra.c',ROOT/'sdk/lib/fenv.c'])
        if archives: flags+=['-DMOS_SDK_PICO_MATH']
        runtime=[ROOT/'sdk/lib/entry.S',ROOT/'sdk/lib/context.S',ROOT/'sdk/lib/runtime.c',ROOT/'sdk/lib/wide.c',ROOT/'sdk/lib/time.c',ROOT/'sdk/lib/libc.c',ROOT/'sdk/lib/stdio_files.c',ROOT/'sdk/lib/scan.c',ROOT/'src/memory.c',*extra]
        if upstream_include is not None:
            flags=[x for x in flags if x!='-I'+str(ROOT/'sdk/include')]
            flags+=['-isystem',str(upstream_include),'-I'+str(ROOT/'ports/picolibc/include')]
            runtime=[ROOT/'sdk/lib/entry.S',ROOT/'ports/picolibc/pico_port.c']
        objs=[]
        for i,s in enumerate([*runtime,*sources]):
            o=d/f'{i}.o';subprocess.run([cc,*flags,'-c',str(s),'-o',str(o)],check=True);objs.append(str(o))
        exe=d/'app.elf';subprocess.run([ld,'-T',str(script),'--gc-sections','--no-undefined','--fatal-warnings','-o',str(exe),*['--undefined='+x for x in exports],*objs,'--start-group',*map(str,archives),'--end-group'],check=True)
        raw=exe.read_bytes()
    if struct.unpack_from('<Q',raw,24)[0]!=BASE+ENTRY:raise ValueError('wrong entry')
    shoff=struct.unpack_from('<Q',raw,40)[0];esz,count,names=struct.unpack_from('<HHH',raw,58)
    no,ns=struct.unpack_from('<QQ',raw,shoff+names*esz+24);names_data=raw[no:no+ns]
    if symbols is not None:
        for i in range(count):
            off=shoff+i*esz
            typ=struct.unpack_from('<I',raw,off+4)[0]
            if typ!=2:continue
            pos,sz,link,_,_,ent=struct.unpack_from('<QQIIQQ',raw,off+24)
            so,ss=struct.unpack_from('<QQ',raw,shoff+link*esz+24)
            st=raw[so:so+ss]
            for j in range(pos,pos+sz,ent):
                no,info,other,idx,val,length=struct.unpack_from('<IBBHQQ',raw,j)
                if idx and no:
                    name=st[no:].split(b'\0',1)[0].decode('ascii')
                    symbols[name]=val
    code=None;data=b'';mem=0
    for i in range(count):
        off=shoff+i*esz;nameoff,typ,flags,addr,pos,sz=struct.unpack_from('<IIQQQQ',raw,off);name=names_data[nameoff:].split(b'\0',1)[0]
        if sz and typ in (4,9):raise ValueError('unresolved relocations')
        if not sz or not flags&2:continue
        if name==b'.text' and addr==BASE+ENTRY and typ==1:code=raw[pos:pos+sz]
        elif name==b'.data' and addr==DATA and typ==1:data=raw[pos:pos+sz];mem=max(mem,sz)
        elif name==b'.bss' and typ==8 and addr>=DATA:mem=max(mem,addr-DATA+sz)
        else:raise ValueError(f'unsupported allocated section {name}')
    if not code or not data or len(data)>mem or mem>0x4000:raise ValueError('invalid code/data layout')
    code_end=ENTRY+len(code);data_off=(code_end+4095)&~4095;n=data_off+len(data)
    if n>16380:raise ValueError(f'ELF size {n} exceeds 16380-byte file limit')
    e=bytearray(n);e[:16]=b'\x7fELF'+bytes([2,1,1])+bytes(9)
    struct.pack_into('<HHIQQQIHHHHHH',e,16,2,183,1,BASE+ENTRY,64,0,0,64,56,2,0,0,0)
    struct.pack_into('<IIQQQQQQ',e,64,1,5,0,BASE,BASE,code_end,code_end,4096)
    struct.pack_into('<IIQQQQQQ',e,120,1,6,data_off,DATA,DATA,len(data),mem,4096)
    e[176:180]=b'MS20';e[ENTRY:code_end]=code;e[data_off:]=data
    return e
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('sources',nargs='+',type=Path);p.add_argument('-o','--output',required=True,type=Path);p.add_argument('--compiler',default='clang');p.add_argument('--linker',default='ld.lld');p.add_argument('--float',action='store_true',help='enable hardware FP and bounded %%f');p.add_argument('--math-archive',type=Path,action='append',default=[],help='compatible Picolibc math archive (experimental)');a=p.parse_args()
    try:e=build(a.sources,a.compiler,a.linker,a.float,a.math_archive)
    except (ValueError,subprocess.CalledProcessError,OSError) as ex:p.exit(1,f'SDK v2 build rejected: {ex}\n')
    a.output.write_bytes(e);print(f'Micro-OS SDK v2 ELF: {len(e)} bytes -> {a.output}')
