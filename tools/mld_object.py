#!/usr/bin/env python3
"""Compile one trusted C module to AArch64 ELF64 ET_REL for the guest MLD linker."""
import argparse, subprocess
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def compile_object(src,out,cc='clang'):
    subprocess.run([cc,'--target=aarch64-none-elf','-std=c17','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-fno-pic','-fno-pie','-fno-common','-fno-unwind-tables','-fno-asynchronous-unwind-tables','-mgeneral-regs-only','-ffixed-x28','-Wall','-Wextra','-I'+str(ROOT/'sdk/include'),'-I'+str(ROOT/'src'),'-c',str(src),'-o',str(out)],check=True)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('source',type=Path);p.add_argument('-o',required=True,type=Path);p.add_argument('--compiler',default='clang');a=p.parse_args()
    compile_object(a.source,a.o,a.compiler)
    if a.o.stat().st_size>16383:p.exit(1,'Object too large for MicroFS\n')
    print(f'MLD relocatable module: {a.o.stat().st_size} bytes -> {a.o}')
