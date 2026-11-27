#!/usr/bin/env python3
from pathlib import Path
import sys, tempfile, subprocess, hashlib, json
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import microfs as fs
import pico_restart as p
ROOT=p.ROOT
with tempfile.TemporaryDirectory() as td:
    t=Path(td);blank=t/'blank.img';blank.write_bytes(bytes(fs.DISK_BYTES));before=hashlib.sha256(blank.read_bytes()).digest()
    fresh=t/'fresh.img';fs.prepare_disk(fresh,blank);assert hashlib.sha256(blank.read_bytes()).digest()==before
    state=fs.read_slots(fresh.read_bytes(),4);assert state[0]==1 and any(n and n[3]==b'projects' for n in state[2])
    # The installer consumes only manifest-verified files. Use real old SDK ELF fixtures.
    p.OUT=t/'out';out=p.OUT/'smoke';out.mkdir(parents=True);records={}
    app=ROOT/'examples/sdk-globals.elf'
    if not app.exists():
        app=t/'app.elf';subprocess.run([sys.executable,str(ROOT/'tools/sdk_build_v2.py'),str(ROOT/'examples/sdk_globals.c'),'-o',str(app)],check=True)
    blob=app.read_bytes()
    for n in p.STAGES['smoke']:
        (out/(n+'.elf')).write_bytes(blob);records[n]={'sha256':p.digest(blob),'size':len(blob)}
    (out/'manifest.json').write_text(json.dumps({'stage':'smoke','passed':records,'failed':{}}))
    dest=t/'smoke.img';p.install('smoke',blank,dest);assert fs.read_slots(dest.read_bytes(),4)[0]==4
    assert hashlib.sha256(blank.read_bytes()).digest()==before
    bad=t/'bad.img';bad.write_bytes(b'X'+bytes(fs.DISK_BYTES-1));target=t/'refused.img'
    try:fs.prepare_disk(target,bad)
    except ValueError:pass
    else:raise AssertionError('nonblank invalid disk accepted')
    assert not target.exists()
    try:fs.prepare_disk(fresh)
    except ValueError:pass
    else:raise AssertionError('overwrote existing image')
    print('PASS: blank-disk smoke installation, preserved source, initialized workspace, corrupt disk/overwrite refusal')
    aliases=['open','close','read','write','lseek','isatty','fstat','unlink','remove','rename','sbrk','time','clock','system','_exit']
    obj=t/'port.o';exe=t/'test'
    subprocess.run(['gcc','-std=gnu11','-O2','-Wall','-Wextra','-Werror','-DMOS_PICO_HOST_TEST','-I'+str(ROOT/'src'),*['-D'+n+'=p_'+n for n in aliases],'-c',str(ROOT/'ports/picolibc/pico_port.c'),'-o',str(obj)],check=True)
    subprocess.run(['gcc','-std=gnu11','-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),str(ROOT/'tests/test_pico_port.c'),str(obj),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
