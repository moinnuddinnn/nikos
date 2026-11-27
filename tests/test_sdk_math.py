"""Host execution of actual math/format/stream functions; no target FPU emulation."""
import ctypes as C, math, random, struct, sys
l=C.CDLL(sys.argv[1]);l.sdk_files_setup();l.sdk_files_output.restype=C.c_char_p
assert l.mos_sdk_math_demo()==0
expected=b'sqrt(2)=1.4142135624\n1/3=0.3333333333\nmagnitude=5.00\nfloor=-3 ceil=-2\nargument root=0.000000\n'
assert l.sdk_files_output()==expected,repr(l.sdk_files_output())
assert l.sdk_math_file_check()==0
for name in ['sqrt','fabs','floor','ceil','trunc','round']:
 f=getattr(l,name);f.argtypes=[C.c_double];f.restype=C.c_double
l.hypot.argtypes=[C.c_double,C.c_double];l.hypot.restype=C.c_double
l.copysign.argtypes=[C.c_double,C.c_double];l.copysign.restype=C.c_double
assert l.sqrt(2)==math.sqrt(2) and math.isnan(l.sqrt(-1))
assert l.hypot(3,4)==5 and math.isclose(l.hypot(1e300,1e300),math.hypot(1e300,1e300),rel_tol=2e-15)
assert l.floor(-2.3)==-3 and l.ceil(-2.3)==-2 and l.trunc(-2.3)==-2 and l.round(-2.5)==-3
assert math.copysign(1,l.sqrt(-0.0))==-1 and l.copysign(2,-0.0)==-2
l.snprintf.argtypes=[C.c_void_p,C.c_size_t,C.c_char_p];l.snprintf.restype=C.c_int
b=C.create_string_buffer(80)
rng=random.Random(193)
values=[0.,-0.,0.5,1.5,2.5,-2.5,0.125,0.375,9.999999999999,1e-310,1e18,math.inf,-math.inf,math.nan]
for _ in range(1000):
 v=struct.unpack('<d',rng.getrandbits(64).to_bytes(8,'little'))[0]
 if math.isfinite(v) and abs(v)<2**63:values.append(v)
for v in values:
 for p in [0,1,2,6,10,12]:
  ref=format(v,f'.{p}f').encode();n=l.snprintf(b,len(b),f'%.{p}f'.encode(),C.c_double(v))
  assert n==len(ref) and b.value==ref,(v,p,b.value,ref,n)
assert l.snprintf(b,4,b'%.2f',C.c_double(12.25))==5 and b.value==b'12.'
assert l.snprintf(None,0,b'%f',C.c_double(1.25))==8
assert l.snprintf(b,len(b),b'%.13f',C.c_double(1.25))==-1
assert l.snprintf(b,len(b),b'%f',C.c_double(1e100))==-1
print('PASS: hardware host sqrt, binary64 math, complex magnitude, exact bounded fixed formatting, formatted MicroFS output')
