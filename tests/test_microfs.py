#!/usr/bin/env python3
import sys, tempfile, struct,zlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import microfs as m
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp); old=p/'old.img'; new=p/'new.img'; source=p/'bytes.bin'
    d=bytearray(8*1024*1024)
    legacy=bytearray(m.V1.size*m.LEGACY_NODES+4)
    m.V1.pack_into(legacy,0,1,1,0,0,b'',b'')
    m.V1.pack_into(legacy,m.V1.size,1,1,0,0,b'apps',b'')
    m.V1.pack_into(legacy,m.V1.size*2,1,0,1,5,b'old.txt',b'hello')
    struct.pack_into('<i',legacy,m.V1.size*m.LEGACY_NODES,1)
    for slot,gen in [(0,9),(1,10)]:
        off=slot*33*512;m.HEADER.pack_into(d,off,m.MAGIC,1,gen,len(legacy),zlib.crc32(legacy));d[off+512:off+512+len(legacy)]=legacy
    d[34*512+77]^=1 # latest legacy slot corrupted; migrate from valid older slot
    old.write_bytes(d); assert m.migrate(old,new)==10 and old.read_bytes()==d
    assert m.read_slots(new.read_bytes(),4)[2][2][4]==b'hello'
    payload=bytes(range(256))*15+b'\x00\xff';source.write_bytes(payload)
    assert m.import_file(new,source,'/apps/bin/raw.bin')==(len(payload),11)
    gen,slot,nodes,cwd=m.read_slots(new.read_bytes(),4)
    assert gen==11 and cwd==1 and any(n and n[1]==1 and n[4]==payload for n in nodes)
    assert new.read_bytes()[:1024*512]==d[:1024*512]
    source.write_bytes(b'x'*16384);before=new.read_bytes()
    try:m.import_file(new,source,'/apps/oversize');raise AssertionError('accepted oversize')
    except ValueError:pass
    assert new.read_bytes()==before
    # Provide the generated disk for an optional C integration cross-check.
    if len(sys.argv)>1:Path(sys.argv[1]).write_bytes(before)
print('PASS: legacy CRC fallback, non-destructive migration, binary import, limits')
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp); old=p/'v2.img'; new=p/'v3.img'; source=p/'source.py'
    disk=bytearray(8*1024*1024); legacy=bytearray(m.V2.size*m.LEGACY_NODES+4)
    m.V2.pack_into(legacy,0,1,1,0,0,0,b'',b'')
    m.V2.pack_into(legacy,m.V2.size,1,1,0,0,0,b'projects',b'')
    m.V2.pack_into(legacy,m.V2.size*2,1,0,0,1,9,b'hello.py',b'print(42)')
    m.V2.pack_into(legacy,m.V2.size*3,1,0,1,1,3,b'raw.bin',b'\0\xff\0')
    struct.pack_into('<i',legacy,m.V2.size*m.LEGACY_NODES,1)
    for slot,gen in [(0,13),(1,14)]:
        off=(128+389*slot)*512
        m.HEADER.pack_into(disk,off,m.MAGIC,2,gen,len(legacy),zlib.crc32(legacy));disk[off+512:off+512+len(legacy)]=legacy
    old.write_bytes(disk);assert m.migrate(old,new)==15 and old.read_bytes()==disk
    gen,slot,nodes,cwd=m.read_slots(new.read_bytes(),4);assert gen==15 and cwd==1 and nodes[2][4]==b'print(42)' and nodes[3][4]==b'\0\xff\0'
    source.write_bytes(b'# comment\r\n'*1000);n,g=m.import_file(new,source,'/projects/large.py',text=True)
    assert n==10000 and g==16
    assert any(x and x[1]==0 and x[4]==b'# comment\n'*1000 for x in m.read_slots(new.read_bytes(),4)[2])
    assert new.read_bytes()[:1024*512]==disk[:1024*512]
    print('PASS: v2 generation-14 migration, original preserved, 10000-byte editable source import')
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp); old=p/'full-v3.img'; new=p/'v4.img'; source=p/'obj'; exported=p/'out'
    disk=bytearray(8*1024*1024); raw=bytearray(m.V3.size*m.LEGACY_NODES+4)
    expected=[]
    for i in range(m.LEGACY_NODES):
        data=bytes([i,0,255])*i if i else b''
        name=f'file{i}'.encode() if i else b''
        m.V3.pack_into(raw,i*m.V3.size,1,int(i==0),int(i!=0),0,len(data),name,data)
        expected.append((int(i==0),int(i!=0),0,name,data))
    struct.pack_into('<i',raw,m.V3.size*m.LEGACY_NODES,0)
    for slot,gen in [(0,37),(1,38)]:
        off=(1024+1541*slot)*512;m.HEADER.pack_into(disk,off,m.MAGIC,3,gen,len(raw),zlib.crc32(raw));disk[off+512:off+512+len(raw)]=raw
    old.write_bytes(disk); assert m.migrate(old,new)==39 and old.read_bytes()==disk
    assert new.stat().st_size==m.DISK_BYTES
    assert new.read_bytes()[:len(disk[:m.BASE*512])]==disk[:m.BASE*512]
    gen,slot,nodes,cwd=m.read_slots(new.read_bytes(),4);assert nodes[:48]==expected and cwd==0 and gen==39
    source.write_bytes(b'\0new\xff');assert m.import_file(new,source,'/new.o')==(5,40)
    assert m.read_slots(new.read_bytes(),4)[2][48][4]==source.read_bytes()
    import subprocess
    subprocess.check_call([sys.executable,str(Path(m.__file__)),'export',str(new),'/new.o',str(exported)])
    assert exported.read_bytes()==source.read_bytes()
    # Corrupt the latest checkpoint, recover the complete migrated snapshot.
    d=bytearray(new.read_bytes());d[(m.BASE+m.STRIDE)*512+512+100]^=1
    assert m.read_slots(d,4)[0]==39
    # reject overlapping extents even when CRC matches
    valid=m.encode(nodes,cwd);off=2*m.V4.size+36;struct.pack_into('<I',valid,off,0)
    try:m.parse_state(valid,4);raise AssertionError('overlapping extents accepted')
    except ValueError:pass
    print('PASS: full 48-node v3 migration, preserved files, extra import, export, CRC fallback, overlap rejection')
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/'disk.img';p.write_bytes(bytes(m.DISK_BYTES));m.check_disk(p)
    with p.open('r+b') as f:f.seek(m.BASE*512);f.write(b'MROS')
    try:m.check_disk(p);raise AssertionError('bad v4 checkpoint accepted')
    except ValueError:pass
    p.write_bytes(bytes(8*1024*1024))
    try:m.check_disk(p);raise AssertionError('undersized disk accepted')
    except ValueError:pass
    print('PASS: disk guard refuses corrupt v4 and undersized legacy images')
