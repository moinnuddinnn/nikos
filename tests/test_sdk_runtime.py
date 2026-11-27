import ctypes as C, datetime as dt, random, sys
l=C.CDLL(sys.argv[1]);arg=int(sys.argv[2]);l.runtime_demo.argtypes=[C.c_uint];l.runtime_output.restype=C.c_char_p
assert l.runtime_demo(arg)==[0,1,42,23][arg]
s=l.runtime_output().decode();assert 'UTC: 2024-02-29 00:00:00 UTC' in s and 'locale=C decimal=.' in s and 'signal=2' in s and 'recovered=7' in s,s
assert ('atexit: cleanup called' in s)==(arg in (0,2)),s
assert ('Assertion failed:' in s)==(arg==1),s
class TM(C.Structure):_fields_=[(x,C.c_int) for x in ['sec','min','hour','mday','mon','year','wday','yday','isdst']]
l.gmtime.argtypes=[C.POINTER(C.c_long)];l.gmtime.restype=C.POINTER(TM);l.mktime.argtypes=[C.POINTER(TM)];l.mktime.restype=C.c_long
l.strftime.argtypes=[C.c_void_p,C.c_size_t,C.c_char_p,C.POINTER(TM)];l.strftime.restype=C.c_size_t
l.time.argtypes=[C.POINTER(C.c_long)];l.time.restype=C.c_long;l.clock.restype=C.c_long
assert l.time(None)==1709164800 and l.clock()==-1
rng=random.Random(194)
for t in [-2208988800,-1,0,951782400,1709164800,4294967295,253402300799]+[rng.randrange(-2208988800,253402300800) for _ in range(300)]:
 d=dt.datetime(1970,1,1,tzinfo=dt.timezone.utc)+dt.timedelta(seconds=t)
 a=l.gmtime(C.byref(C.c_long(t))).contents
 assert (a.year+1900,a.mon+1,a.mday,a.hour,a.min,a.sec,a.wday,a.yday)==(d.year,d.month,d.day,d.hour,d.minute,d.second,(d.weekday()+1)%7,d.timetuple().tm_yday-1)
 assert l.mktime(C.byref(a))==t
 b=C.create_string_buffer(40);assert l.strftime(b,len(b),b'%Y-%m-%d %H:%M:%S %Z',C.byref(a))==23 and b.value.decode()==d.strftime('%Y-%m-%d %H:%M:%S UTC')
print(f'PASS: runtime termination mode {arg}, host context recovery, UTC calendar and C locale')
