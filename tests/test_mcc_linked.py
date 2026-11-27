"""Validate linked ELF and generated calls; dispatch modeled, not CPU execution."""
import ctypes as C, struct, re
from pathlib import Path
from test_mcc import lib, model
fn=lib.mcc_compile_auto
fn.argtypes=[C.c_char_p,C.c_void_p,C.c_void_p,C.c_uint];fn.restype=C.c_uint
valid=lib.trusted_elf_valid;valid.argtypes=[C.c_void_p,C.c_uint];valid.restype=C.c_bool
slot=int(re.search(r'MCC_LINK_SLOT (\d+)u',Path('src/mcc_template.h').read_text())[1])
def build(src,ok=True):
    out=C.create_string_buffer(16380);err=C.create_string_buffer(128)
    n=fn(src.encode(),out,err,len(err));assert bool(n)==ok,(src,err.value)
    if not ok:return
    assert valid(out,n);return out.raw[:n]
class Dispatch:
    def __init__(self):self.seed=1;self.calls=[]
    def __call__(self,x,op):
        self.calls.append(op);x=x if x<2**31 else x-2**32
        if op==1:return abs(x)
        if op==2:self.seed=(self.seed*1103515245+12345)&0x7fffffff;return self.seed
        if op==3:self.seed=x;return 0
        if op==4:return ord(chr(x).upper())
        if op==5:return ord(chr(x).lower())
        if op==6:return int(chr(x).isdigit())
        if op==7:return int(chr(x).isalpha())
        if op==8:return 42
        if op==9:return 1795620000
        raise AssertionError(op)
def run(src):
    e=build(src);assert e[176:180]==b'MS20';assert len(e)<=16380
    assert e[slot:slot+4]==struct.pack('<I',0xf81f0ffe)
    # Locate actual emitted instructions until end of slot (zero padding).
    words=e[slot:slot+1920];end=next((i for i in range(0,len(words),4) if words[i:i+4]==b'\0'*4),len(words))
    d=Dispatch();res=model(bytes(128)+words[:end],linked=True,dispatch=d);return res,d.calls,e
r,c,e=run(Path('examples/mcc_library.c').read_text())
assert r==(0,0,'42\n77\n1\n16\n33\n38\n42\n'),r
assert c==[1,4,6,3,2,2,2,8],c
r,c,_=run('#include <stdlib.h>\nint main(){return abs(-5)+abs(-7)*2;}');assert r[:2]==(19,0)
r,c,_=run('#include <stdlib.h>\nint main(){return abs(-5)/(2-2);}');assert r[:2]==(1,1)
r,c,_=run('#include <time.h>\nint main(){return time(NULL)%100;}');assert r[:2]==(0,0)
assert model(build('int main(){return -13%5;}'))[:2]==(-3,0)
for s in ('#include <math.h>\nint main(){return 0;}','#include <stdlib.h>\nint main(){return malloc(3);}', '#include <time.h>\nint main(){return time(2);}', 'int main(){return rand();}'):
    build(s,False)
Path('/tmp/mos195-linked.elf').write_bytes(e)
print('PASS: fixed-layout SDK linkage, ELF validation, call sequence/stack, library call model, rejected unsupported C')
