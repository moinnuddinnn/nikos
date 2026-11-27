#!/usr/bin/env python3
"""Compare guest-linker relocated bytes to an independent LLD link."""
from pathlib import Path
import re,struct,subprocess,tempfile,sys
ROOT=Path(__file__).resolve().parents[1]
def sections(blob):
    off=struct.unpack_from('<Q',blob,40)[0];ent,n,si=struct.unpack_from('<HHH',blob,58)
    ss=[struct.unpack_from('<IIQQQQIIQQ',blob,off+i*ent) for i in range(n)]
    st=ss[si];names=blob[st[4]:st[4]+st[5]]
    return [(names[s[0]:].split(b'\0',1)[0].decode(),s) for s in ss]
text=(ROOT/'src/mld_template.h').read_text()
macro=lambda name:int(re.search(r'#define '+name+r' (0x[0-9a-f]+|\d+)u',text)[1],0)
co,do,da=map(macro,['MLD_CODE_OFF','MLD_DATA_OFF','MLD_DATA_ADDR']);base=0x040d0000
# MLD deliberately does not coalesce or reorder mergeable strings. Disable
# that independent LLD optimization in reference copies to compare exact bytes.
work=tempfile.TemporaryDirectory(); paths=[]
for i,x in enumerate(sys.argv[1:-1]):
    b=bytearray(Path(x).read_bytes()); so=struct.unpack_from('<Q',b,40)[0]
    for j,(_,sec) in enumerate(sections(b)):
        struct.pack_into('<Q',b,so+64*j+8,sec[2]&~48)
    path=Path(work.name)/f'input{i}.o';path.write_bytes(b);paths.append(path)
result=Path(sys.argv[-1]).read_bytes()
exports=re.findall(r'\{"(\w+)", (0x[0-9a-f]+)u\}',text)
code,data=16,0;lines=['ENTRY(main)','SECTIONS {'];entries=[]
for obj,path in enumerate(paths):
    for j,(name,s) in enumerate(sections(path.read_bytes())):
        _,typ,flags,_,_,size,_,_,align,_=s
        if not flags&2:continue
        rw=bool(flags&1);a=align or 1
        pos=((data if rw else code)+a-1)&-a
        addr=(da if rw else base+co)+pos
        out=(do if rw else co)+pos
        if rw:data=pos+size
        else:code=pos+size
        if not size:continue
        sec=f'.mld_{obj}_{j}';lines.append(f' {sec} 0x{addr:x} : {{ "{path}"({name}) }}')
        entries.append((sec,addr,out,size,typ))
lines+=[' /DISCARD/ : { *(.comment .note* .llvm_addrsig) }','}']
lines += [f'{n} = {v};' for n,v in exports]
with tempfile.TemporaryDirectory() as d:
    d=Path(d);script=d/'layout.ld';script.write_text('\n'.join(lines));exe=d/'ref.elf'
    subprocess.run(['ld.lld','--no-relax','--no-undefined','-T',str(script),'-o',str(exe),*map(str,paths)],check=True)
    ref=exe.read_bytes();rs=dict(sections(ref));count=0
    for sec,addr,out,size,typ in entries:
        s=rs[sec];assert s[3]==addr and s[5]==size,(sec,s)
        expected=bytes(size) if typ==8 else ref[s[4]:s[4]+size]
        assert expected==result[out:out+size],f'relocated bytes differ: {sec}'
        count+=size
    main=struct.unpack_from('<Q',ref,24)[0]
    w=struct.unpack_from('<I',result,co)[0];imm=w&0x3ffffff
    if imm&(1<<25):imm-=1<<26
    assert w>>26==5 and base+co+4*imm==main
print(f'PASS: {count} module bytes match independent LLD link; entry branch matches main')
