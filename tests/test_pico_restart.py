#!/usr/bin/env python3
"""Host checks only: synthetic archive tests plumbing, not actual math accuracy."""
from pathlib import Path
import subprocess, sys, tempfile, hashlib
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pico_restart as p
import microfs as fs

with tempfile.TemporaryDirectory() as td:
    t=Path(td)
    assert len(p.CASES)==39 and len(p.STAGES['core'])==11
    for name in p.CASES:
        src=t/'probe.c';src.write_text(p.source(name))
        subprocess.run(['clang','--target=aarch64-none-elf','-std=c17','-Os','-ffreestanding','-fno-builtin','-DMOS_SDK_PICO_MATH','-I'+str(p.ROOT/'sdk/include'),'-c',str(src),'-o',str(t/'probe.o')],check=True)
        syms=subprocess.check_output(['readelf','-Ws',str(t/'probe.o')],text=True)
        assert any(line.split()[-1:]==[name] and ' UND ' in line for line in syms.splitlines()),name
    print('PASS: 39 AArch64 probe sources compile and reference intended symbols')
    # A test-only archive with simple stand-ins; never distributed or installed outside this temp dir.
    (t/'standin.c').write_text('double sin(double x){return x*0.8414709848078965;} double cos(double x){return x*0.5403023058681398;} double log(double x){return x*0.2302585092994046;}')
    subprocess.run(['clang','--target=aarch64-none-elf','-Os','-ffreestanding','-fno-builtin','-ffunction-sections','-c',str(t/'standin.c'),'-o',str(t/'standin.o')],check=True)
    subprocess.run(['llvm-ar','rcs',str(t/'fixture.a'),str(t/'standin.o')],check=True)
    p.pico.archives=lambda:[t/'fixture.a'];p.OUT=t/'out';p.build('smoke')
    disk=t/'base.img'; dest=t/'test.img';nodes=[None]*fs.NODES;nodes[0]=(1,0,0,b'/',b'');nodes[1]=(0,0,0,b'keep.txt',b'preserve')
    data=bytearray(fs.DISK_BYTES);fs.commit(data,nodes,0,1,0);disk.write_bytes(data);before=hashlib.sha256(data).digest()
    p.install('smoke',disk,dest)
    assert hashlib.sha256(disk.read_bytes()).digest()==before
    state=fs.read_slots(dest.read_bytes(),4);ns=state[2];assert ns[1]==nodes[1]
    parent=next(i for i,n in enumerate(ns) if n and n[3]==b'pico-restart')
    for name in p.STAGES['smoke']:
        n=next(n for n in ns if n and n[2]==parent and n[3]==(name+'.elf').encode());assert n[4]==(p.OUT/'smoke'/(name+'.elf')).read_bytes()
    try:p.install('smoke',disk,dest)
    except ValueError:pass
    else:raise AssertionError('overwrote test disk')
    (p.OUT/'smoke/sin.elf').write_bytes(b'bad')
    bad=t/'bad.img'
    try:p.install('smoke',disk,bad)
    except ValueError:pass
    else:raise AssertionError('accepted corrupted probe')
    assert not bad.exists() and hashlib.sha256(disk.read_bytes()).digest()==before
    print('PASS: loader validation, disposable disk, exact imports, overwrite refusal and tamper rejection (synthetic archive only)')
