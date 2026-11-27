#!/usr/bin/env python3
"""Offline MicroFS v4 migration and file import. Stop QEMU first."""
import argparse, os, struct, tempfile, zlib
from pathlib import Path
SECTOR=512
MAGIC=0x534f524d
LEGACY_NODES=48
NODES=4096
POOL_CAP=4*1024*1024
UNIT=256
DISK_BYTES=32*1024*1024
# Explicit little-endian AArch64 layout. Byte 2 is the v2 binary flag.
V1=struct.Struct('<BB2xiI24s256s')
V2=struct.Struct('<BBBx i I 24s4096s')
HEADER=struct.Struct('<5I')
V3=struct.Struct('<BBBx i I 24s16384s')
V4=struct.Struct('<BBBx i I 24s II')
BASE=8192
META=V4.size*NODES+8
STRIDE=1+(META+POOL_CAP+511)//512
FORMATS={1:(0,33,V1),2:(128,389,V2),3:(1024,1541,V3),4:(BASE,STRIDE,V4)}
assert V1.size==292 and V2.size==4132 and V3.size==16420 and V4.size==44

def parse_state(raw, version):
    fmt=FORMATS[version][2]; count=NODES if version==4 else LEGACY_NODES
    if version==4:
        if len(raw)<META: raise ValueError('short metadata')
        cwd,used=struct.unpack_from('<iI',raw,V4.size*NODES)
        if used>POOL_CAP or used%UNIT or len(raw)!=META+used: raise ValueError('invalid arena length')
        extents=[]
    else:
        if len(raw)!=fmt.size*count+4: raise ValueError('wrong state length')
        cwd=struct.unpack_from('<i',raw,fmt.size*count)[0]
    nodes=[]
    for i in range(count):
        a=fmt.unpack_from(raw,i*fmt.size)
        if version==1: active,di,parent,n,name,data=a; binary=0
        elif version==4:
            active,di,binary,parent,n,name,off,cap=a
            if not active: nodes.append(None);continue
            if di:
                if off or cap or n: raise ValueError('invalid directory extent')
                data=b'\0'
            else:
                if not cap or cap>16384 or cap%UNIT or off%UNIT or off+cap>used or n>=cap: raise ValueError('invalid extent')
                extents.append((off,off+cap));data=raw[META+off:META+off+cap]
        else: active,di,binary,parent,n,name,data=a
        if not active: nodes.append(None); continue
        if active!=1 or di not in (0,1) or binary not in (0,1) or n>=len(data) or b'\0' not in name or (not di and data[n]!=0): raise ValueError('invalid node')
        nodes.append((di,binary,parent,name.split(b'\0',1)[0],data[:n]))
    if version==4:
        end=0
        for lo,hi in sorted(extents):
            if lo!=end: raise ValueError('overlapping or missing extent')
            end=hi
        if end!=used: raise ValueError('unallocated arena bytes')
    if not nodes[0] or not nodes[0][0] or nodes[0][2]!=0 or not 0<=cwd<count or not nodes[cwd] or not nodes[cwd][0]: raise ValueError('invalid root/cwd')
    names=set()
    for i,node in enumerate(nodes):
        if not node or i==0: continue
        parent=node[2]; key=(parent,node[3])
        if key in names: raise ValueError('duplicate child')
        names.add(key)
        if not 0<=parent<count or not nodes[parent] or not nodes[parent][0]: raise ValueError('invalid parent')
        seen={i}
        while parent:
            if parent in seen: raise ValueError('directory cycle')
            if not 0<=parent<count or not nodes[parent] or not nodes[parent][0]: raise ValueError('invalid ancestor')
            seen.add(parent); parent=nodes[parent][2]
    return nodes,cwd

def read_slots(disk,version):
    base,stride,fmt=FORMATS[version];results=[]
    for slot in range(2):
        off=(base+slot*stride)*SECTOR
        if len(disk)<off+SECTOR: continue
        magic,ver,gen,n,crc=HEADER.unpack_from(disk,off)
        if (magic,ver)!=(MAGIC,version) or not gen: continue
        if version==4:
            if not META<=n<=META+POOL_CAP: continue
        elif n!=fmt.size*LEGACY_NODES+4: continue
        raw=disk[off+SECTOR:off+SECTOR+n]
        if len(raw)!=n or zlib.crc32(raw)!=crc: continue
        try: state=parse_state(raw,version)
        except ValueError: continue
        results.append((gen,slot,*state))
    return max(results,key=lambda x:(x[0],-x[1])) if results else None

def encode(nodes,cwd):
    if len(nodes)>NODES: raise ValueError('too many nodes')
    raw=bytearray(META); pool=bytearray()
    for i,node in enumerate(nodes):
        if node:
            di,binary,parent,name,data=node
            off=cap=0
            if not di:
                if len(data)>16383: raise ValueError('file too large')
                off=len(pool);cap=(len(data)+UNIT)//UNIT*UNIT
                if off+cap>POOL_CAP: raise ValueError('filesystem data arena full')
                pool.extend(data);pool.extend(bytes(cap-len(data)))
            V4.pack_into(raw,i*V4.size,1,di,binary,parent,len(data),name,off,cap)
    struct.pack_into('<iI',raw,V4.size*NODES,cwd,len(pool))
    raw.extend(pool);parse_state(raw,4)
    return raw

def commit(disk,nodes,cwd,generation,slot):
    if generation>=0xffffffff: raise ValueError('generation limit reached')
    off=(BASE+STRIDE*slot)*SECTOR
    if len(disk)<(BASE+2*STRIDE)*SECTOR: raise ValueError('disk too small')
    raw=encode(nodes,cwd)
    disk[off:off+SECTOR]=bytes(SECTOR)
    disk[off+SECTOR:off+SECTOR+len(raw)]=raw
    HEADER.pack_into(disk,off,MAGIC,4,generation+1,len(raw),zlib.crc32(raw))

def save_atomic(path,disk):
    path=Path(path)
    with tempfile.NamedTemporaryFile(dir=path.parent,prefix='.microfs-',delete=False) as f:
        tmp=Path(f.name)
        try:
            f.write(disk); f.flush(); os.fsync(f.fileno())
            os.replace(tmp,path)
        finally:
            if tmp.exists(): tmp.unlink()

def has_header(disk,version):
    base,stride,_=FORMATS[version]
    return any(disk[(base+slot*stride)*SECTOR:(base+slot*stride)*SECTOR+4]==struct.pack('<I',MAGIC) for slot in range(2))

def latest_state(disk):
    state=read_slots(disk,4)
    if state: return state
    if has_header(disk,4): raise ValueError('no valid v4 checkpoint; refusing silent legacy fallback')
    return read_slots(disk,3) or read_slots(disk,2) or read_slots(disk,1)

def check_disk(path):
    disk=path.read_bytes()
    if len(disk)<DISK_BYTES: raise ValueError('disk too small; migrate legacy disk into a new image')
    if read_slots(disk,4): return
    if has_header(disk,4): raise ValueError('no valid v4 checkpoint; preserve disk and recover a backup')
    if any(has_header(disk,v) for v in (3,2,1)): raise ValueError('legacy checkpoint detected; migrate to v4 before boot')
    # An entirely blank image is the only no-checkpoint disk accepted.
    if any(disk): raise ValueError('unrecognized nonblank disk; refusing to boot')

def migrate(src,dst):
    if dst.exists(): raise ValueError('destination already exists; refusing overwrite')
    disk=bytearray(src.read_bytes())
    if read_slots(disk,4): raise ValueError('source already has v4 state; copy it instead')
    if has_header(disk,4): raise ValueError('damaged v4 source; refusing downgrade to a legacy checkpoint')
    old=read_slots(disk,3) or read_slots(disk,2) or read_slots(disk,1)
    if not old: raise ValueError('no valid v1/v2/v3 checkpoint; boot old OS and sync first')
    gen,_,nodes,cwd=old
    nodes.extend([None]*(NODES-len(nodes)))
    if len(disk)<DISK_BYTES: disk.extend(bytes(DISK_BYTES-len(disk)))
    commit(disk,nodes,cwd,gen,0); save_atomic(dst,disk)
    return gen+1

def fresh_image():
    """A valid empty v4 image, with usable workspace directories."""
    nodes=[None]*NODES
    nodes[0]=(1,0,0,b'',b'')
    for i,name in enumerate((b'home',b'system',b'projects',b'apps'),1):
        nodes[i]=(1,0,0,name,b'')
    nodes[5]=(0,0,2,b'version.txt',b'Micro-OS 2.0 preview')
    nodes[6]=(0,0,1,b'readme.txt',b'Type studio to open Micro Studio. Run sync to save.')
    nodes[7]=(0,0,3,b'hello.py',b'print("Hello from Micro Studio!")\nfor i in range(5):\n    print(i*i)\n')
    nodes[8]=(0,0,3,b'hello.c',b'#include <stdio.h>\nint main(void) {\n    puts("Hello from Micro Studio!");\n    return 0;\n}\n')
    disk=bytearray(DISK_BYTES)
    commit(disk,nodes,0,0,0)
    return disk

def prepare_image(source=None):
    if source is None:return fresh_image()
    disk=source.read_bytes()
    if read_slots(disk,4):
        if len(disk)<DISK_BYTES:raise ValueError('valid v4 checkpoint in undersized disk; preserve source')
        return bytearray(disk)
    if not any(disk) and len(disk)==DISK_BYTES:return fresh_image()
    if has_header(disk,4):raise ValueError('damaged v4 checkpoint; preserve original and recover a backup')
    old=read_slots(disk,3) or read_slots(disk,2) or read_slots(disk,1)
    if not old:raise ValueError('nonblank or wrong-size disk has no valid checkpoint; refusing initialization')
    gen,_,nodes,cwd=old
    nodes.extend([None]*(NODES-len(nodes)))
    out=bytearray(disk)
    if len(out)<DISK_BYTES:out.extend(bytes(DISK_BYTES-len(out)))
    commit(out,nodes,cwd,gen,0)
    return out

def prepare_disk(dst,source=None):
    if dst.exists():raise ValueError('destination already exists; choose a new disk')
    disk=prepare_image(source)
    with tempfile.TemporaryDirectory(dir=dst.parent) as td:
        work=Path(td)/'new.img';work.write_bytes(disk)
        os.link(work,dst) # no clobber, even if destination appears concurrently
    return read_slots(disk,4)[0]

def import_file(path,src,dest,text=False):
    disk=bytearray(path.read_bytes()); old=read_slots(disk,4)
    if not old: raise ValueError('no v4 checkpoint; migrate or boot and sync first')
    gen,slot,nodes,cwd=old
    data=src.read_bytes()
    if len(data)>16383: raise ValueError('file exceeds 16383 bytes')
    if text and any(b not in (9,10,13) and not 32<=b<=126 for b in data): raise ValueError('text import requires ASCII')
    if text: data=data.replace(b'\r\n',b'\n');
    if text and b'\r' in data: raise ValueError('bare CR in text file')
    if not dest.startswith('/'): raise ValueError('destination must be absolute')
    parts=dest[1:].split('/')
    if any(not p or p in ('.','..') or len(p.encode())>23 or any(ord(c)<33 or ord(c)>126 for c in p) for p in parts): raise ValueError('invalid path component')
    parent=0
    for idx,part in enumerate(parts):
        name=part.encode(); final=idx==len(parts)-1
        match=next((i for i,n in enumerate(nodes) if i and n and n[2]==parent and n[3]==name),None)
        if match is None:
            match=next((i for i,n in enumerate(nodes) if i and n is None),None)
            if match is None: raise ValueError('filesystem full')
        elif bool(nodes[match][0])==final: raise ValueError('file/directory conflict')
        if final: nodes[match]=(0,0 if text else 1,parent,name,data)
        elif nodes[match] is None: nodes[match]=(1,0,parent,name,b'')
        parent=match
    commit(disk,nodes,cwd,gen,1-slot); save_atomic(path,disk)
    return len(data),gen+1

def main():
    p=argparse.ArgumentParser(description=__doc__); sub=p.add_subparsers(dest='command',required=True)
    a=sub.add_parser('prepare');a.add_argument('destination',type=Path);a.add_argument('--source',type=Path)
    a=sub.add_parser('migrate');a.add_argument('source',type=Path);a.add_argument('destination',type=Path)
    a=sub.add_parser('import');a.add_argument('disk',type=Path);a.add_argument('source',type=Path);a.add_argument('destination');a.add_argument('--text',action='store_true')
    a=sub.add_parser('inspect');a.add_argument('disk',type=Path)
    a=sub.add_parser('check');a.add_argument('disk',type=Path)
    a=sub.add_parser('export');a.add_argument('disk',type=Path);a.add_argument('source');a.add_argument('destination',type=Path)
    args=p.parse_args()
    try:
        if args.command=='prepare': print(f'Prepared v4 generation {prepare_disk(args.destination,args.source)}; source untouched')
        elif args.command=='migrate': print(f'Migrated to v4 generation {migrate(args.source,args.destination)}; source untouched')
        elif args.command=='import':
            n,g=import_file(args.disk,args.source,args.destination,args.text);print(f'Imported {n} bytes; generation {g}')
        elif args.command=='check': check_disk(args.disk); print('Disk format check OK')
        elif args.command=='export':
            d=args.disk.read_bytes(); state=latest_state(d)
            if not state: raise ValueError('no valid checkpoint')
            nodes=state[2]; at=0
            if not args.source.startswith('/'): raise ValueError('source must be absolute')
            for part in args.source[1:].split('/'):
                at=next((i for i,n in enumerate(nodes) if i and n and n[2]==at and n[3]==part.encode()),-1)
                if at<0: raise ValueError('source not found')
            if nodes[at][0]: raise ValueError('source is directory')
            with args.destination.open('xb') as out: out.write(nodes[at][4])
            print(f'Exported {len(nodes[at][4])} bytes')
        else:
            d=args.disk.read_bytes(); state=latest_state(d)
            if not state: raise ValueError('no valid checkpoint')
            gen,slot,nodes,cwd=state; print(f'generation={gen}, slot={slot}, cwd={cwd}, entries={sum(n is not None for n in nodes)}/{len(nodes)}')
            for i,n in enumerate(nodes):
                if n: print(i,n[2],n[3].decode('ascii',errors='replace'), 'dir' if n[0] else ('binary' if n[1] else 'text'),len(n[4]))
    except (OSError,ValueError) as e: p.exit(1,f'Error: {e}\n')
if __name__=='__main__':main()
