# C17 library coverage audit (v1.9.11)

File-backed stdin redirection and conservative remove/rename are implemented in v1.9.11. The upstream math probe target compiles/link-tests separate programs only after a successful Picolibc build. MLD now supports guest-side linking of a bounded ET_REL subset against selected SDK functions; full compiler and library conformance remain pending.

Scope: the host-built SDK, not MCC's syntax support. This is a source-level inventory of the included library and a list of release gates, not a formal standards conformance report. Compiler-provided headers must be audited with the target compiler. Hosted C17 conformance requires more than a list of function names. Optional facilities and any implementation-defined behavior must be documented.

| Standard header | Current coverage | Key outstanding gate |
| --- | --- | --- |
| assert.h | assert / NDEBUG | termination semantics audit |
| complex.h | creal, cimag, cabs (double) | full complex functions/types |
| ctype.h | ASCII classification/case | locale conformance |
| errno.h | selected error codes, per-run errno | audit library errors |
| fenv.h | AArch64 register controls | full FP environment behavior tests |
| float.h | compiler | target and long-double audit |
| inttypes.h | LP64 PRI/SCN, max-width conversions | target ABI/locale tests |
| iso646.h | compiler | audit |
| limits.h | compiler | target audit |
| locale.h | C / initial C.UTF-8 | locale and library integration |
| math.h | basic and binary64 extensions | upstream math, float/long double, accuracy/flags |
| setjmp.h | assembly implementation | additional ABI tests |
| signal.h | synchronous raise | standard semantics audit |
| stdalign.h | compiler | audit |
| stdarg.h | compiler | ABI tests |
| stdatomic.h | compiler | atomic runtime and memory model audit |
| stdbool.h | compiler | audit |
| stddef.h | compiler | audit |
| stdint.h | compiler | audit |
| stdio.h | unbuffered files, redirected stdin, bounded formatting/scanning, file-only rename/remove | interactive stdin, full formatting, streams lifecycle, buffering, file management, wide I/O |
| stdlib.h | heap, integer conversion, sorting, termination, PRNG | floating conversion, full stdlib and environment semantics |
| stdnoreturn.h | compiler | audit |
| string.h | core memory and strings | complete standards behavior tests |
| tgmath.h | not implemented | type-generic math over full math and complex functions |
| threads.h | not implemented | support or document permitted optional omission |
| time.h | RTC, calendar, UTC | CPU-time accounting and format coverage |
| uchar.h | Unicode conversion | standards edge-case/state audit |
| wchar.h | wide strings, conversion | wide streams, formatting, numeric conversion |
| wctype.h | ASCII classification | locale and classification behavior |

## v2.0 release gates

1. Reproduce and run an upstream C-library build for the real AArch64 SDK; integrate and verify the OS-specific hooks. Do not count an unfetched archive as implemented.
2. Implement an application console protocol with blocking input, cancellation and fault-safe cleanup, and complete file-stream operations and format conversions. Add tests for EOF, errors, positioning, limits and persistence.
3. Remove the restrictive native code/file-size bottleneck without weakening isolation; support writable data and runtime helper symbols for upstream libraries. Use the existing trusted runner only for trusted code.
4. Port a real compiler/linker (TinyCC candidate) or explicitly document its missing capabilities. Verify source created in Micro Edit can build against the actual library without host-side application compilation.
5. Compile and execute header, function, edge-case and ABI conformance tests under the actual guest; document all failures/optional exclusions. Preserve disk and regression compatibility.

Until these gates pass, MicroLibC is an experimental partial C library. No claim of hosted ISO C17 conformance is warranted. Graphics remains after the library/toolchain milestone.
