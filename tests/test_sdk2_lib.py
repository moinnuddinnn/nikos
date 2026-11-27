import ctypes as C, sys, struct
lib=C.CDLL(sys.argv[1]);ctx=C.create_string_buffer(65536+16);addr=(C.addressof(ctx)+15)&~15
lib.mos_sdk_test_context.argtypes=[C.c_void_p];lib.mos_sdk_test_context(addr)
lib.mos_sdk_start.argtypes=[C.c_uint32];lib.mos_sdk_start(42)
assert lib.mos_sdk_globals()==0
n=struct.unpack('<I',C.string_at(addr,4))[0]
assert C.string_at(addr+16,n).decode()=='initial: counter=10 visits=0 selected=7\nupdated: counter=52 visits=1\nsorted: 1 3 7 9\nsearch: 7\n'
for name in ['strspn','strcspn','strxfrm']:
 f=getattr(lib,name);f.restype=C.c_size_t
lib.strspn.argtypes=lib.strcspn.argtypes=[C.c_char_p,C.c_char_p]
assert lib.strspn(b'123abc',b'0123456789')==3
assert lib.strcspn(b'abc:def',b':')==3
lib.strpbrk.argtypes=[C.c_char_p,C.c_char_p];lib.strpbrk.restype=C.c_char_p
assert lib.strpbrk(b'abc:def',b':')==b':def'
assert lib.strpbrk(b'abc',b'x') is None
lib.strxfrm.argtypes=[C.c_void_p,C.c_char_p,C.c_size_t]
b=C.create_string_buffer(8);assert lib.strxfrm(b,b'hello',8)==5 and b.value==b'hello'
assert lib.strxfrm(None,b'hello',0)==5
print('PASS: SDK v2 example host execution, qsort/bsearch, string span/search and C locale transform')
