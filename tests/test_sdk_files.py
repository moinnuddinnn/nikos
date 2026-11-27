import ctypes as C,sys
l=C.CDLL(sys.argv[1]);l.sdk_files_setup();l.sdk_files_output.restype=C.c_char_p
assert l.mos_sdk_files_demo()==0
assert l.sdk_files_output()==b'1\n4\n9\n16\n25\n36\n49\n64\n81\n100\nFile written and read successfully!\n'
r=l.sdk_files_edges();assert r==0, f'file edge failure line {r}'
print('PASS: actual SDK stdio + MicroFS protected handler, formatted text, binary chunks, seeking, append, EOF, errors, capacity and handle limits')
