"""Host C implementation tests; no AArch64 machine code is executed here."""
import ctypes as C, sys, struct
lib=C.CDLL(sys.argv[1]);ctx=C.create_string_buffer(65536+16);addr=(C.addressof(ctx)+15)&~15
lib.mos_sdk_test_context.argtypes=[C.c_void_p];lib.mos_sdk_test_context(addr)
lib.mos_sdk_start.argtypes=[C.c_uint32];lib.mos_sdk_start(42)
assert lib.mos_sdk_demo()==0
n,flags,err,arg=struct.unpack('<IIiI',C.string_at(addr,16));assert not flags and arg==42
text=C.string_at(addr+16,n).decode();assert text=='MicroLibC SDK: 13 bytes\nparsed=42, hex=2a\nsum=30, argument=42\nupper=M\n',repr(text)
lib.mos_sdk_start(0)
for name,args in [('malloc',[C.c_size_t]),('calloc',[C.c_size_t,C.c_size_t]),('realloc',[C.c_void_p,C.c_size_t])]:
    f=getattr(lib,name);f.argtypes=args;f.restype=C.c_void_p
lib.free.argtypes=[C.c_void_p];lib.free.restype=None
p=lib.malloc(17);q=lib.calloc(16,4);assert p and q and p%16==q%16==0 and C.string_at(q,64)==bytes(64)
C.memmove(p,b'hello',5);r=lib.realloc(p,300);assert r and C.string_at(r,5)==b'hello'
lib.free(q);lib.free(r);large=lib.malloc(64000);assert large;assert not lib.malloc(1000);lib.free(large)
assert not lib.calloc(C.c_size_t(-1).value,2)
assert not lib.realloc(None,C.c_size_t(-1).value)
lib.mos_sdk_start(0)
lib.strtol.argtypes=[C.c_char_p,C.POINTER(C.c_char_p),C.c_int];lib.strtol.restype=C.c_long
end=C.c_char_p();assert lib.strtol(b' -0x2a!',C.byref(end),0)==-42 and end.value==b'!'
assert lib.strtol(b'999999999999999999999999',None,10)==2**63-1
lib.mos_errno_location.restype=C.POINTER(C.c_int);assert lib.mos_errno_location()[0]==34
b=C.create_string_buffer(5);lib.snprintf.argtypes=[C.c_void_p,C.c_size_t,C.c_char_p];assert lib.snprintf(b,5,b'%s %d',C.c_char_p(b'hello'),C.c_int(42))==8 and b.value==b'hell'
assert lib.snprintf(None,0,b'%lld',C.c_longlong(-2**63))==20
assert lib.snprintf(b,5,b'%f',C.c_double(1))==-1
lib.mos_sdk_start(0)
for i in range(896):assert lib.putchar(65)==65
assert lib.putchar(66)==-1
assert struct.unpack('<II',C.string_at(addr,8))==(896,1)
print('PASS: SDK libc host demo, heap alignment/realloc/coalescing/exhaustion, integer conversions, formatting and output bounds')
