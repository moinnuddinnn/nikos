#!/usr/bin/env python3
"""Experimental upstream-only SDK, using Picolibc headers and POSIX adapters."""
import argparse, subprocess, sys
from pathlib import Path
import sdk_build_v2 as sdk
ROOT=sdk.ROOT
BUILD=ROOT/'build/picolibc-full'; PREFIX=ROOT/'build/pico-full-install'
def call(*cmd): subprocess.run([str(x) for x in cmd],check=True,cwd=ROOT)
def compile_library():
    source=ROOT/'third_party/picolibc'
    if not (source/'meson.build').is_file():raise ValueError('Run make pico-fetch first')
    if not (BUILD/'meson-private/coredata.dat').exists():
        call('meson','setup',BUILD,source,'--cross-file',ROOT/'ports/picolibc/aarch64.ini','--prefix',PREFIX,'--buildtype=minsize','-Dmultilib=false','-Dtests=false','-Dsemihost=false','-Dpicocrt=false','-Dpicocrt-lib=false','-Dsingle-thread=true','-Dthread-local-storage=false','-Dinitfini-array=false','-Dfreestanding=true','-Dposix-io=true','-Dposix-console=true','-Dmb-capable=true','-Dio-wchar=true','-Dprintf-percent-n=true','-Dio-long-double=true','-Dspecsdir='+str(PREFIX/'specs'))
    call('meson','compile','-C',BUILD);call('meson','install','-C',BUILD)
def runtime_archive():
    path=Path(subprocess.check_output(['aarch64-linux-gnu-gcc','-print-libgcc-file-name'],text=True).strip())
    if not path.is_file() or path.name!='libgcc.a':raise ValueError('AArch64 libgcc.a not found')
    machine=subprocess.check_output(['aarch64-linux-gnu-gcc','-dumpmachine'],text=True).strip()
    if not machine.startswith('aarch64'):raise ValueError('wrong compiler architecture')
    return path

def build_app(sources,output):
    headers=list(PREFIX.rglob('picolibc.h'))
    if len(headers)!=1:raise ValueError('Run make pico-full-build first; expected one installed picolibc.h')
    libs=[]
    for name in ('libm.a','libc.a'):
        paths=list(PREFIX.rglob(name))
        if len(paths)>1:raise ValueError('ambiguous '+name)
        if paths:libs.append(paths[0])
    if not any(x.name=='libc.a' for x in libs):raise ValueError('No upstream libc archive')
    data=sdk.build(sources,floating=True,archives=[*libs,runtime_archive()],upstream_include=headers[0].parent)
    output.parent.mkdir(parents=True,exist_ok=True);output.write_bytes(data)
    print(f'Picolibc SDK ELF: {len(data)} bytes -> {output}; guest verification pending')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest='action',required=True);sub.add_parser('build');a=sub.add_parser('app');a.add_argument('sources',nargs='+',type=Path);a.add_argument('-o',type=Path,required=True);args=p.parse_args()
    try:
        if args.action=='build':compile_library()
        else:build_app(args.sources,args.o)
    except (OSError,ValueError,subprocess.CalledProcessError) as e:p.exit(1,f'Picolibc SDK: {e}\n')
