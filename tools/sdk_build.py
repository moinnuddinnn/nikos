#!/usr/bin/env python3
"""Build a trusted Micro-OS SDK executable with Clang/LLD, NOT the guest MCC."""
import argparse, struct, subprocess, tempfile
from pathlib import Path
from make_c_elf import elf_text
ROOT=Path(__file__).resolve().parents[1]
SCRIPT='''ENTRY(program)
SECTIONS {
 . = 128;
 .text : { KEEP(*(.text.entry)) *(.text .text.*) *(.rodata .rodata.*) }
 .writable : { *(.data .data.* .bss .bss.* COMMON .got .got.* .sdata .sdata.* .sbss .sbss.* .tdata .tdata.* .tbss .tbss.* .init_array .fini_array) }
 ASSERT(SIZEOF(.writable) == 0, "SDK ABI disallows writable globals and GOT")
 /DISCARD/ : { *(.comment .note* .eh_frame* .llvm_addrsig .ARM.attributes) }
}
'''
def build(sources,cc,ld):
    with tempfile.TemporaryDirectory() as directory:
        d=Path(directory); script=d/'link.ld';script.write_text(SCRIPT)
        flags=['--target=aarch64-none-elf','-std=c17','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-fPIC','-fvisibility=hidden','-ffunction-sections','-fdata-sections','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-mgeneral-regs-only','-ffixed-x28','-Wall','-Wextra','-I'+str(ROOT/'sdk/include'),'-I'+str(ROOT/'src')]
        objects=[]
        for i,s in enumerate([ROOT/'sdk/lib/entry.S',ROOT/'sdk/lib/libc.c',ROOT/'src/memory.c',*sources]):
            o=d/f'{i}.o';subprocess.run([cc,*flags,'-c',str(s),'-o',str(o)],check=True);objects.append(str(o))
        exe=d/'app.elf';subprocess.run([ld,'-T',str(script),'--gc-sections','--no-undefined','--fatal-warnings','-o',str(exe),*objects],check=True)
        raw=exe.read_bytes()
        if struct.unpack_from('<Q',raw,24)[0]!=128:raise ValueError('entry not at 128')
        shoff=struct.unpack_from('<Q',raw,40)[0];esz,count,names=struct.unpack_from('<HHH',raw,58)
        no,ns=struct.unpack_from('<QQ',raw,shoff+names*esz+24);names_data=raw[no:no+ns]
        for i in range(count):
            off=shoff+i*esz;nameoff,typ,flags=struct.unpack_from('<IIQ',raw,off);sz=struct.unpack_from('<Q',raw,off+32)[0];name=names_data[nameoff:].split(b'\0',1)[0]
            if sz and flags&2 and name!=b'.text':raise ValueError(f'unsupported allocated section: {name}')
            if sz and typ in (4,9):raise ValueError('unresolved relocations')
        code=elf_text(raw)
    n=128+len(code)
    if not 132<=n<=16380:raise ValueError(f'SDK ELF size {n} outside 132..16380')
    e=bytearray(n);e[:16]=b'\x7fELF'+bytes([2,1,1])+bytes(9)
    struct.pack_into('<HHIQQQIHHHHHH',e,16,3,183,1,128,64,0,0,64,56,1,0,0,0)
    struct.pack_into('<IIQQQQQQ',e,64,1,5,0,0,0,n,n,16);e[120:124]=b'MS19';e[128:]=code
    return e
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('sources',nargs='+',type=Path);p.add_argument('-o','--output',required=True,type=Path);p.add_argument('--compiler',default='clang');p.add_argument('--linker',default='ld.lld');a=p.parse_args()
    try: e=build(a.sources,a.compiler,a.linker)
    except (ValueError,subprocess.CalledProcessError,OSError) as ex:p.exit(1,f'SDK build rejected: {ex}\n')
    a.output.write_bytes(e);print(f'Micro-OS SDK ELF: {len(e)} bytes -> {a.output}')
