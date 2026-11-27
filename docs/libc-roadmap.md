# MicroLibC completion gate (proposed v2.0)

Target: a hosted ISO C17-oriented library for Micro-OS, with the full header/API inventory audited and supported functions verified on AArch64. A freestanding compiler's headers alone do not qualify. C17 permits certain optional features to be absent if appropriately advertised; any optional omissions and non-conformances must be recorded. POSIX compatibility is separate. Do not label a partial port as complete.

Recommended upstream: Picolibc (https://github.com/picolibc/picolibc), OS integration notes https://github.com/picolibc/picolibc/blob/main/doc/os.md and build notes https://github.com/picolibc/picolibc/blob/main/doc/build.md. It is designed for embedded systems, supports AArch64, and separates console and file I/O from the library. No upstream source is bundled or integrated yet. Pin a released revision and review its component licenses before redistribution.

| Header group | Current v1.9 SDK | Completion work |
|---|---|---|
| string.h, ctype.h | partial, C locale | complete APIs, locale-aware behavior where required |
| stdlib.h, errno.h | partial | complete conversions, qsort/bsearch, rand, exit/atexit, environment and errors |
| stdio.h | partial output | FILE streams, full format and scan, input, seek, buffering, errors, file lifecycle |
| math.h, complex.h, tgmath.h, fenv.h | not supported | use upstream libm, enable and verify FP state, exceptions and rounding |
| time.h | not supported | clock/timer service, wall-clock policy, date conversion |
| locale.h, wchar.h, wctype.h, uchar.h | not supported | locale and multibyte/wide-character semantics |
| signal.h, setjmp.h, assert.h | not supported | application termination, signals and jump context |
| threads.h, stdatomic.h | compiler provides some atomics; no C threads service | implement or explicitly declare supported optional features and limits |
| float.h, limits.h, stdint.h, inttypes.h, stddef.h, stdarg.h, stdalign.h, stdbool.h, stdnoreturn.h, iso646.h | compiler-provided subset; not audited | complete header audit and format macro tests |

Major prerequisites:
1. Replace the single-RX-segment loader with bounds-checked separate code/rodata/data/BSS mappings, guard pages, ABI startup, heap and application stack. Expand file sizes and entry capacity; current 16 KiB file limit is inadequate for a full library and compiler.
2. Implement per-application handles and synchronous filesystem/console IPC, stdin, permissions, seek, stat and termination. Add time service and a watchdog. Native programs must not receive ambient hardware access.
3. Build pinned upstream Picolibc for AArch64 with a documented OS port, avoiding semihosting or Linux syscall assumptions. Supply real OS hooks, not stubs returning fabricated success; test standard functions and upstream suites.
4. Integrate a general C compiler/linker (TinyCC candidate) with the same SDK and header search. In-guest compilation and library linking is a separate acceptance gate; MCC's subset cannot achieve this yet.
5. Run actual guest conformance/regression tests, including heap exhaustion, FILE errors, floating-point, wide characters, time and program termination. Publish a precise supported/unsupported matrix. Graphics can start in parallel, but v2.0 should not be marked complete if these requirements remain unmet.

This is a technical target, not a guarantee that a complete hosted C implementation can be finished in one release. Dynamic process creation and POSIX are not implied by ISO C17 library completeness.
