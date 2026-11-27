# Micro-OS v1.4 freestanding memory link fix

Apply from the existing micro-os-phase14 directory with `unzip -o ~/Downloads/micro-os-v1.4-memory-fix.zip`. This replaces Makefile and adds src/memory.c, tests/test_memory.c and this note. It does not modify disk.img, system.xml or the editor sources. Back up any custom Makefile first.

The reported GCC AArch64 optimized build emitted a reference to memset while linking terminal.elf without libc. All 11 PDs now link a local weak implementation of memset, memcpy, memmove and memcmp; volatile byte accesses prevent the compiler from turning the implementation into a self-call. These are simple correctness-first routines, not optimized libc.

Run `make clean && make test && make && make run`. The tests and test-compiler passed on the host, and all 11 PDs linked separately with AArch64 Clang/LLD and stub Microkit functions. The actual GNU AArch64 toolchain, Microkit SDK and QEMU boot were not available for verification here.
