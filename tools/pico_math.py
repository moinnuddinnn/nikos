#!/usr/bin/env python3
"""Optional experimental Picolibc 1.8.10 math-only build; never links host libc."""
from pathlib import Path
import argparse, subprocess, sys, tempfile
import sdk_build_v2
root=Path(__file__).resolve().parents[1]
source=root/'third_party/picolibc'; build=root/'build/picolibc'; prefix=root/'build/pico-install'
def run(*args):subprocess.run([str(x) for x in args],check=True,cwd=root)
def compile_pico():
    if not (source/'meson.build').exists():raise SystemExit('Run make pico-fetch first')
    if not (build/'meson-private/coredata.dat').exists():
        run('meson','setup',build,source,'--cross-file',root/'ports/picolibc/aarch64.ini','--prefix',prefix,
            '--buildtype=minsize','-Dmultilib=false','-Dtests=false','-Dsemihost=false','-Dpicocrt=false',
            '-Dpicocrt-lib=false','-Dsingle-thread=true','-Dthread-local-storage=false',
            '-Dwant-math-errno=false','-Dinitfini-array=false','-Dfreestanding=true','-Dspecsdir='+str(prefix/'specs'))
    run('meson','compile','-C',build);run('meson','install','-C',build)
def archives():
    # Picolibc may put libm into libc.a; never select an arbitrary system archive.
    libs=[]
    for name in ('libm.a','libc.a'):
        paths=list(prefix.rglob(name))
        if len(paths)>1:raise SystemExit(f'Ambiguous {name} under {prefix}: {paths}')
        if paths and paths[0].resolve() not in libs:libs.append(paths[0].resolve())
    if not libs:raise SystemExit('Run make pico-build first; no installed archives found')
    return libs

def demo():
    libs=archives()
    run(sys.executable,root/'tools/sdk_build_v2.py','--float',*[x for p in libs for x in ('--math-archive',p)],root/'examples/sdk_pico_math.c','-o',root/'build/sdk-pico-math.elf')

# Separate executables avoid pulling every libm routine into the tiny code arena.
PROBES = {
    'sin': ('sin(x)', 1., 0.8414709848078965),
    'cos': ('cos(x)', 1., 0.5403023058681398),
    'tan': ('tan(x)', 0.5, 0.5463024898437905),
    'exp': ('exp(x)', 1., 2.718281828459045),
    'log': ('log(x)', 10., 2.302585092994046),
    'log10': ('log10(x)', 100., 2.),
    'pow': ('pow(x, 0.5)', 9., 3.),
    'atan': ('atan(x)', 1., 0.7853981633974483),
    'asin': ('asin(x)', 0.5, 0.5235987755982989),
    'acos': ('acos(x)', 0.5, 1.0471975511965979),
    'atan2': ('atan2(x, 1.0)', 1., 0.7853981633974483),
}
def probe_source(name):
    expr,x,expected=PROBES[name]
    return (f'#include <math.h>\n#include <stdio.h>\nint main(void){{ volatile double x={x!r}; '
            f'double y={expr}; double d=y-({expected!r}); '
            f'if(!(d>=-1e-12 && d<=1e-12)){{puts("{name}: FAIL");return 1;}} '
            f'puts("{name}: OK");return 0;}}\n')

def probes():
    libs=archives()
    out=root/'build/pico-probes';out.mkdir(parents=True,exist_ok=True)
    failures=[]
    for name in PROBES:
        target=out/(name+'.elf');target.unlink(missing_ok=True)
        try:
            with tempfile.TemporaryDirectory() as td:
                p=Path(td)/'probe.c';p.write_text(probe_source(name));symbols={}
                image=sdk_build_v2.build([p],floating=True,archives=libs,symbols=symbols)
                if name not in symbols:raise ValueError(f'no linked symbol {name}')
                target.write_bytes(image)
            print(f'LINK PASS {name}: {len(image)} bytes (guest execution pending)')
        except (ValueError,subprocess.CalledProcessError,OSError) as e:
            failures.append(name);print(f'LINK FAIL {name}: {e}',file=sys.stderr)
    if failures:raise SystemExit('Unlinked probes: '+', '.join(failures))
    print('All link probes passed; import and execute separately to verify numerical results.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('action',choices=['build','demo','probes']);a=p.parse_args()
    if a.action=='build':compile_pico()
    elif a.action=='demo':demo()
    else:probes()
