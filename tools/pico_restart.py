#!/usr/bin/env python3
"""Staged manual Picolibc verification, using unchanged v1.9.11 guest loader."""
import argparse, hashlib, json, os, subprocess, sys, tempfile
from pathlib import Path
import pico_math as pico
import sdk_build_v2 as sdk
import microfs
ROOT=sdk.ROOT
OUT=ROOT/'build/pico-restart'
CASES={name:(name,expr,repr(x),repr(y),'1e-12') for name,(expr,x,y) in pico.PROBES.items()}
for name,expr,x,y in [
 ('sinh','sinh(x)',1.,1.1752011936438014),('cosh','cosh(x)',1.,1.5430806348152437),
 ('tanh','tanh(x)',1.,0.7615941559557649),('asinh','asinh(x)',1.,0.881373587019543),
 ('acosh','acosh(x)',2.,1.3169578969248166),('atanh','atanh(x)',0.5,0.5493061443340548),
 ('exp2','exp2(x)',3.,8.),('expm1','expm1(x)',0.5,0.6487212707001282),
 ('log1p','log1p(x)',0.5,0.4054651081081644),('log2','log2(x)',8.,3.),
 ('cbrt','cbrt(x)',-27.,-3.),('erf','erf(x)',1.,0.8427007929497149),
 ('erfc','erfc(x)',1.,0.15729920705028513),('tgamma','tgamma(x)',5.,24.),
 ('lgamma','lgamma(x)',5.,3.1780538303479458),('remainder','remainder(x,2.0)',5.5,-0.5),
 ('fma','fma(x,2.0,1.0)',3.,7.),('hypot','hypot(x,4.0)',3.,5.),
 ('sqrt','sqrt(x)',2.,1.4142135623730951),('nearbyint','nearbyint(x)',2.5,2.),
 ('rint','rint(x)',3.5,4.),('logb','logb(x)',8.,3.),
 ]:CASES[name]=(name,expr,repr(x),repr(y),'1e-12')
for name,expr,x,y in [('sinf','sin(x)',1.,0.8414709848),('cosf','cos(x)',1.,0.5403023059),('sqrtf','sqrt(x)',2.,1.4142135624),('powf','pow(x,2.0f)',3.,9.),('expf','exp(x)',1.,2.7182818285),('logf','log(x)',10.,2.302585093)]:
    CASES[name]=(name,expr,repr(x)+'f',repr(y),'2e-6')

# Start with three probes; expand only after manual guest verification.
STAGES={'smoke': ('sin','cos','log'), 'core': tuple(pico.PROBES), 'all':tuple(CASES)}
def source(name):
    symbol,expr,x,y,tol=CASES[name]
    t='float' if x.endswith('f') else 'double'
    # Explicit float symbols: no generic-dispatch dependency in this test.
    if t=='float':expr=symbol+expr[expr.index('('):]
    return f'''#include <math.h>
#include <stdio.h>
int main(void){{volatile {t} x={x}; double y=(double)({expr}); double d=y-({y}); if(!(d>=-({tol}) && d<=({tol}))){{puts("{name}: FAIL");return 1;}} puts("{name}: OK");return 0;}}
'''
def digest(data):return hashlib.sha256(data).hexdigest()
def build(stage):
    libs=pico.archives(); out=OUT/stage;out.mkdir(parents=True,exist_ok=True)
    manifest=out/'manifest.json';manifest.unlink(missing_ok=True)
    records={};failures={}
    with tempfile.TemporaryDirectory() as td:
        tmp=Path(td);validator=tmp/'validate'
        subprocess.run(['gcc','-std=c11','-O2','-I'+str(ROOT/'src'),str(ROOT/'tests/test_sdk_file_elf.c'),str(ROOT/'src/trusted_elf.c'),'-o',str(validator)],check=True)
        for name in STAGES[stage]:
            target=out/(name+'.elf');target.unlink(missing_ok=True)
            try:
                src=tmp/'probe.c';src.write_text(source(name));syms={}
                data=sdk.build([src],floating=True,archives=libs,symbols=syms)
                if name not in syms:raise ValueError('required math symbol absent')
                target.write_bytes(data)
                subprocess.run([str(validator),str(target)],check=True,stdout=subprocess.DEVNULL)
                records[name]={'sha256':digest(data),'size':len(data)}
                print(f'LINK PASS {name}: {len(data)} bytes (guest not tested)',flush=True)
            except (ValueError,subprocess.CalledProcessError,OSError) as e:
                target.unlink(missing_ok=True);failures[name]=str(e);print(f'LINK FAIL {name}: {e}',file=sys.stderr,flush=True)
    manifest.write_text(json.dumps({'stage':stage,'passed':records,'failed':failures},indent=2)+'\n')
    print(f'{len(records)}/{len(STAGES[stage])} linked and loader-validated; guest results pending.')
    if failures:raise SystemExit(1)

def install(stage,source_disk,destination):
    # Always a new test disk. The input disk is never written.
    if destination.exists() or destination.resolve()==source_disk.resolve():raise ValueError('destination exists or is the source disk; choose a new test disk')
    out=OUT/stage;report=json.loads((out/'manifest.json').read_text())
    if report['stage']!=stage or report['failed'] or set(report['passed'])!=set(STAGES[stage]):raise ValueError('stage has incomplete or failed build')
    files=[]
    for name in STAGES[stage]:
        f=out/(name+'.elf');data=f.read_bytes();r=report['passed'][name]
        if digest(data)!=r['sha256'] or len(data)!=r['size']:raise ValueError(f'stale or changed probe: {name}')
        files.append((name,f))
    image=microfs.prepare_image(source_disk)
    # Keep all modifications private until the complete stage is ready.
    with tempfile.TemporaryDirectory(dir=destination.parent) as td:
        work=Path(td)/'test.img';work.write_bytes(image)
        for name,f in files:microfs.import_file(work,f,'/pico-restart/'+name+'.elf')
        os.link(work,destination) # atomic publication, cannot overwrite
    commands=''.join(f'nativeexec /pico-restart/{name}.elf 0\n' for name,_ in files)
    (out/'guest-commands.txt').write_text(commands)
    print(f'Created {destination} with {len(files)} probes; original {source_disk} untouched.')
    print(f'Boot with: make run DISK_IMAGE={destination}')
    print('Run one command at a time after the filesystem restore message:')
    print(commands,end='')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest='action',required=True)
    b=sub.add_parser('build');b.add_argument('stage',choices=STAGES)
    i=sub.add_parser('install');i.add_argument('stage',choices=STAGES);i.add_argument('source',type=Path);i.add_argument('destination',type=Path)
    a=p.parse_args()
    try:
        if a.action=='build':build(a.stage)
        else:install(a.stage,a.source,a.destination)
    except (OSError,ValueError,KeyError,subprocess.CalledProcessError) as e:p.exit(1,f'Error: {e}\n')
