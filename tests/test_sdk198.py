import ctypes as C, sys, math, random, struct
l=C.CDLL(sys.argv[1]);l.sdk_files_setup();l.sdk_files_output.restype=C.c_char_p
r=l.mos_sdk_stdio_demo();assert r==0,(r,l.sdk_files_output())
expected=b'Ada      +042 0x002a\nAlan     -007 0x00ff\nparsed=17 code=42\nstandard streams OK\nint64=9223372036854775807\nFormatted input and output OK\n'
assert l.sdk_files_output()==expected,repr(l.sdk_files_output())
r=l.sdk198_edges();assert r==0,f'edge failure at line {r}'
print('PASS: SDK formatted input/output, actual MicroFS stream reads, pushback, position, EOF and integer conversions')
for name in ['fmin','fmax','fdim','fmod','nextafter']:
 f=getattr(l,name);f.argtypes=[C.c_double,C.c_double];f.restype=C.c_double
for name in ['ldexp','scalbn']:
 f=getattr(l,name);f.argtypes=[C.c_double,C.c_int];f.restype=C.c_double
l.frexp.argtypes=[C.c_double,C.POINTER(C.c_int)];l.frexp.restype=C.c_double
l.modf.argtypes=[C.c_double,C.POINTER(C.c_double)];l.modf.restype=C.c_double
r=random.Random(198)
values=[0.,-0.,1.,-1.,2.5,1e-320,1e300,math.inf,-math.inf,math.nan]
for _ in range(2000):values.append(struct.unpack('<d',r.getrandbits(64).to_bytes(8,'little'))[0])
for x in values:
 if math.isnan(x):continue
 e=C.c_int();a=l.frexp(x,C.byref(e));b,k=math.frexp(x);assert a==b and e.value==k,(x,a,e.value,b,k)
 y=C.c_double();a=l.modf(x,C.byref(y));b,k=math.modf(x);assert a==b and y.value==k
 if math.isfinite(x):
  assert l.ldexp(l.frexp(x,C.byref(e)),e.value)==x
  for z in (2.5, 1e-300, -1e300):
   assert l.fmod(x,z)==math.fmod(x,z),(x,z,l.fmod(x,z),math.fmod(x,z))
 assert l.nextafter(x,0.)==math.nextafter(x,0.)
assert math.copysign(1,l.fmin(-0.,0.))==-1 and math.copysign(1,l.fmax(-0.,0.))==1
assert l.fmin(math.nan,2)==2 and l.fmax(2,math.nan)==2
assert l.fdim(3,1)==2 and l.fdim(1,3)==0
print('PASS: binary64 extensions compared with Python math on 2,000+ bit patterns; no target FP execution')
