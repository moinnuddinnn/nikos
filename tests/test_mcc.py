"""Exercise emitted words in a small independent instruction model, not a CPU emulator.
Real AArch64 execution is tested by the QEMU smoke test in README-v1.8.md.
"""
import ctypes as C, struct, sys
from pathlib import Path
lib=C.CDLL(sys.argv[1]); compile_c=lib.mcc_compile
compile_c.argtypes=[C.c_char_p,C.c_void_p,C.c_void_p,C.c_uint];compile_c.restype=C.c_uint

def compile(src,ok=True):
    b=C.create_string_buffer(2048); e=C.create_string_buffer(128)
    n=compile_c(src.encode(),b,e,len(e))
    assert bool(n)==ok,(src,e.value,n)
    if not ok:
        assert e.value.startswith(b'cc: line ');return
    elf=b.raw[:n];assert elf[:7]==b'\x7fELF\x02\x01\x01' and elf[120:124]==b'MC18'
    assert struct.unpack_from('<Q',elf,96)[0]==n
    return elf

def signed(x):return x if x<2**31 else x-2**32

def sext(x,n):return x-(1<<n) if x>>(n-1) else x

def model(elf, linked=False, dispatch=None):
    words=struct.unpack('<'+'I'*((len(elf)-128)//4),elf[128:]);r=[0]*32;mem=[0]*1024;stack=[];pc=0;eq=False;hs=False;cmp=0;lr=-1;frame_depth=0
    for steps in range(300000):
        assert 0<=pc<len(words);i=words[pc];old=pc;pc+=1
        if i==0xf81f0ffe:stack.append(('lr',lr))
        elif i==0xf84107fe:tag,lr=stack.pop();assert tag=='lr'
        elif linked and i in (0xa9bf0be1,0xa9bf43ef,0xa9bf7ff1):
            a,b={0xa9bf0be1:(1,2),0xa9bf43ef:(15,16),0xa9bf7ff1:(17,31)}[i];stack.append((r[a],r[b]))
        elif linked and i in (0xa8c10be1,0xa8c143ef,0xa8c17ff1):
            a,b={0xa8c10be1:(1,2),0xa8c143ef:(15,16),0xa8c17ff1:(17,31)}[i];r[a],r[b]=stack.pop()
        elif linked and i==0xd63f0040:
            result=dispatch(r[0],r[1]);lr=pc;r[1:19]=[0xdead]*18;r[0]=result
        elif i==0xd65f03c0:
            if lr!=-1:
                pc=lr;continue
            assert not stack;end=mem[0];assert 2<=end<=256 and end%2==0
            text=''.join(str(signed(mem[j+1]))+'\n' if mem[j]==1 else chr(mem[j+1]) for j in range(2,end,2));return signed(r[0]),mem[1],text
        elif i==0x910003ef:frame_depth=len(stack)
        elif i==0x910001ff:del stack[frame_depth:]
        elif i&0xffe00000==0x52800000:r[i&31]=(i>>5)&65535
        elif i&0xffe00000==0x72a00000:r[i&31]=(r[i&31]&65535)|(((i>>5)&65535)<<16)
        elif i&0xfc000000==0x94000000:lr=pc;pc=old+sext(i&0x3ffffff,26)
        elif i&0xfc000000==0x14000000:pc=old+sext(i&0x3ffffff,26)
        elif i&0xff000010==0x54000000:
            cond=i&15;assert cond in (0,1,2)
            if (eq if cond==0 else not eq if cond==1 else hs):pc=old+sext((i>>5)&0x7ffff,19)
        elif i==0xf81f0fe0:stack.append(r[0])
        elif i==0xf81f0fe9:stack.append(r[9])
        elif i&0xffc003ff==0x7100001f:hs=r[0]>=((i>>10)&4095);eq=r[0]==((i>>10)&4095);cmp=signed(r[0])-((i>>10)&4095)
        elif i&0xffc003ff==0x11000009:r[9]=(r[0]+((i>>10)&4095))&0xffffffff
        elif i==0xb8695820:r[0]=mem[r[9]]
        elif i==0xb8295820:mem[r[9]]=r[0]
        elif i==0xf84107e9:r[9]=stack.pop()
        elif i==0x2a0003ea:r[10]=r[0]
        elif i==0x2a0903e0:r[0]=r[9]
        elif i==0x2a0a03e0:r[0]=r[10]
        elif i==0x0b000120:r[0]=r[9]+r[0]
        elif i==0x4b000120:r[0]=r[9]-r[0]
        elif i==0x1b007d20:r[0]=r[9]*r[0]
        elif i==0x1ac00d20:r[0]=int(signed(r[9])/signed(r[0]))
        elif i==0x1ac00d2a:r[10]=int(signed(r[9])/signed(r[0]))
        elif i==0x1b00a540:r[0]=r[9]-r[10]*r[0]
        elif i==0x4b0003e0:r[0]=-r[0]
        elif i==0x11000400:r[0]+=1
        elif i==0x51000400:r[0]-=1
        elif i==0x11000610:r[16]+=1
        elif i==0x71000631:r[17]-=1;eq=r[17]==0
        elif i==0x7104021f:hs=r[16]>=256
        elif i==0x7100001f:eq=r[0]==0
        elif i==0x6b00013f:cmp=signed(r[9])-signed(r[0])
        elif i in (0x1a9f17e0,0x1a9f07e0,0x1a9fa7e0,0x1a9fd7e0,0x1a9fc7e0,0x1a9fb7e0):r[0]=int({0x1a9f17e0:cmp==0,0x1a9f07e0:cmp!=0,0x1a9fa7e0:cmp<0,0x1a9fd7e0:cmp>0,0x1a9fc7e0:cmp<=0,0x1a9fb7e0:cmp>=0}[i])
        elif i&0xffc003ff==0xb9400020:r[0]=mem[(i>>10)&4095]
        elif i&0xffc003ff==0xb9000020:mem[(i>>10)&4095]=r[0]
        elif i==0xb8305820:mem[r[16]]=r[0]
        elif i==0xb8305829:mem[r[16]]=r[9]
        elif i==0xb9000030:mem[0]=r[16]
        elif i==0xb9000429:mem[1]=r[9]
        else:raise AssertionError(f'unknown instruction {i:08x}')
        r[0]&=0xffffffff
    raise AssertionError('model execution timeout')

src=Path('examples/mcc_squares.c').read_text();elf=compile(src)
assert model(elf)==(0,0,''.join(f'{i*i}\n' for i in range(10)))
assert model(compile('int main(void){ puts("Hello"); printf("world\\n"); return 7; }'))==(7,0,'Hello\nworld\n')
assert model(compile('int main(){int n=5; int s=0; while(n>0){s=s+n; n--;} if(s==15) printf("%d\\n",s); else return 1; return 0;}'))==(0,0,'15\n')
assert model(compile('int main(){printf("%d\\n", (2+3)*4-3); printf("%d\\n", -12/3);return 0;}'))==(0,0,'17\n-4\n')
assert model(compile('int main(){return 1+(2/0);}'))[:2]==(1,1)
assert model(compile('int main(){while(1){}return 0;}'))[:2]==(1,1)
assert model(compile('int main(){for(int i=0;i<200;i++)printf("%d\\n",i);return 0;}'))[:2]==(1,1)
for src in ('int main(){return ;}','int main(){return nope;}','int main(){for(int i=0;i<1;i++){}return i;}','int main(){int *p;}', 'int main(){printf("%f",1);}', 'int main(){puts("'+('a'*100)+'");}'):compile(src,False)
Path('/tmp/mos18-squares.elf').write_bytes(elf)
print('PASS: MCC native ELF structure, branches, integer expressions, output, loop/print limits, rejected syntax (instruction model)')
