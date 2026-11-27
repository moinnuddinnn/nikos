"""New compiler tests: modeled AArch64, actual ELF validator, no CPU execution."""
from pathlib import Path
from test_mcc import compile, model
from test_mcc_linked import run, build

r,c,e=run(Path('examples/mcc_arrays.c').read_text())
assert r==(0,0,'9\n4\n49\n1\n16\n79\n5\n'),r
assert c==[1],c
Path('/tmp/mos197-arrays.elf').write_bytes(e)
assert model(compile('int square(int x){return x*x;} int main(){return square(3)+square(4);}'))[:2]==(25,0)
assert model(compile('int add(int x,int y){return x+y;} int twice(int x){return add(x,x);} int main(){return twice(4)+add(twice(5),twice(6));}'))[:2]==(30,0)
assert model(compile('int f(void){return 42;} int main(){f();return f();}'))[:2]==(42,0)
assert model(compile('int main(){int a[4]={2,3};int b[3];b[1]=a[0]+a[1];return b[1]+a[3];}'))[:2]==(5,0)
assert model(compile('int main(){int a[3]={1,2,0}; a[a[0]]=a[0]+a[1]; return a[1];}'))[:2]==(3,0)
assert model(compile('int main(){int a[2];return a[-1];}'))[:2]==(1,1)
assert model(compile('int main(){int a[2];a[2]=9;return 0;}'))[:2]==(1,1)
assert model(compile('int f(int x){int a[1];return a[x];} int main(){return 3+f(2);}'))[:2]==(1,1)
assert model(compile('int main(){return \'A\'+\'\\n\';}'))[:2]==(75,0)
r,c,_=run('#include <ctype.h>\nint f(int x){return toupper(x);} int main(){return f(\'m\');}');assert r[:2]==(77,0) and c==[4]
r,c,_=run('#include <stdlib.h>\nint f(int x){int a[2]={1,2};return a[abs(x)];} int main(){return 10+f(-1);}');assert r[:2]==(12,0)
for s in ('int main(){int a[0];return 0;}', 'int main(){int a[33];return 0;}', 'int main(){int a[1]={1,2};return 0;}', 'int main(){int a[2];return a;}', 'int f(int x){return f(x);} int main(){return f(1);}', 'int f(int x){return g(x);} int g(int x){return x;} int main(){return f(1);}', 'int f(int x,int y,int z){return x;} int main(){return 0;}', 'int f(int x){return x;} int main(){return f();}', 'int f(int x){return x;} int main(){int f=1;return f;}', "int main(){return 'ab';}"):
    build(s,False)
print('PASS: bounded arrays, helper functions, nested two-argument calls, character literals, linked library calls, bounds and failure unwinding')

assert model(compile('int main(){return (0&&(1/0))+(1||(1/0))+!0;}'))[:2]==(2,0)
assert model(compile('int main(){int a[2]={1,2};int i=3;if(i<2&&a[i])return 5;return 0;}'))[:2]==(0,0)
assert model(compile('int main(){return 1||0&&0;}'))[:2]==(1,0)
r,c,_=run('#include <stdlib.h>\nint main(){return 1||rand();}');assert r[:2]==(1,0) and not c
print('PASS: logical precedence, short-circuit evaluation and skipped library calls')
