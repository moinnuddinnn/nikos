# v1.9.10

- MicroFS v4: 4096 nodes, packed 4 MiB variable-length data arena, two variable-length CRC checkpoints.
- Non-destructive migration from v1/v2/v3, disk format guard, export command and paged ls.
- Stress tests for full metadata/data capacity, reclaim, persistence and legacy migration.
- Existing 16,383-byte file maximum and trusted native executable limit unchanged.

## v1.9.8

- Add SDK formatted input, one-byte pushback, file positions and standard streams (stdin has no keyboard backend).
- Expand output formats, integer conversions, LP64 `<inttypes.h>` and binary64 math.
- Add guest demonstrations and host/ELF validation tests. Retain the working disk and MCC template.
- Document remaining C17 requirements; upstream library fetch/build and QEMU guest tests remain pending.

# v1.9.7

- Added fixed-size local integer arrays, checked indexed loads and stores, brace initialization.
- Added native helper functions, zero to two integer arguments, nested nonrecursive calls and LR save/restore.
- Added character literals and short-circuit logical operators.
- Expanded compiler-local storage and rebuilt fixed-layout MicroLibC template; existing disk and executable formats unchanged.
- Added instruction-model and editor/FS integration coverage. Actual guest execution pending.

# v1.9.4

- Added ABI v2 application startup/termination wrapper, `exit`, `_Exit`, `quick_exit`, `atexit`, `at_quick_exit`, `abort`, assertions and synchronous signal handlers.
- Added native AArch64 `setjmp`/`longjmp` (nonvolatile registers, stack and FP callee-saved registers in floating builds).
- Added RTC protected call to console service, UTC calendar conversion and C locale support.
- Added `rand`, `srand`, `strtok`, `strerror`, no-environment/command-processor behavior.
- Preserved disk format, previous SDK ABI layouts and all 12 PDs.
- Host runtime tests and production ELF structural validation passed; actual target execution is pending.

## v1.9.1
- Add fixed-address two-segment SDK v2 ELF, per-invocation data/BSS reset and private RW mapping.
- Add qsort/bsearch and additional C-locale string functions. Preserve legacy SDK and MCC.
- Add host, loader and filesystem regression tests. Full guest execution pending.

# v1.9 — MicroLibC SDK bootstrap

- Real linked memory, string, ASCII ctype, heap, integer conversion and limited formatting functions.
- Host Clang/LLD SDK builder and native runner ABI; 16 KiB SDK code mapping, 64 KiB scratch and stack.
- Large binary transport over existing MicroFS mailbox; no disk migration.
- Guest MCC remains the v1.8 subset. Full hosted libc and upstream integration pending.

# v1.8 — MCC native compiler preview

- In-guest integer C subset compiler and native AArch64 ELF generation.
- `cc`, `crun`, editor Ctrl+R for `.c`, atomic binary output and native runner output ABI.
- Preserves MicroFS v3 and Python support; full SDK/QEMU execution pending.

# v1.3

- Binary MicroFS v2, 4095-byte files, offline migration/import, raw nativeexec.
- Explicit child stop on fault; real kernel warning verification pending.

# v1.2

- Added trusted C ELF bundles, separate supervised worker, explicit fault quarantine.
- Kept disk format and restricted loader compatible.

# Micro-OS changelog

## v1.1 — two native console operations with bounded queued IPC

- New Clang-compiled `examples/multi.c`: calls a runner-provided native ABI
  service twice (`print_decimal(x)` and `print_hex(x)`) and returns `x`.
- New `tools/make_multi_elf.py` creates a strictly allowlisted 184-byte ELF64
  for AArch64; entry 124, 60-byte instruction sequence, 248-character Base64.
- Replaced console's single slot with an 8-entry SPSC ring carrying operation
  ID and number; acquire/release index publication and consumer acknowledgement.
- Console service emits decimal or uppercase 8-digit hexadecimal output.
- Retained existing v1.0 numerical log ABI and previous native examples.
- Updated console-service mapping to RW **only** to acknowledge the ring.
- Extended ELF, application-IPC, and console tests to cover the new mode.
- All previous filesystem and persistent disk storage functionality retained.

## v1.0 — restricted native C-to-console-service ABI

Added independent console-service PD and a single-log callback interface.

## v0.9 and earlier

The earlier stages established the microkernel boot, UART driver, isolated
shell, RAM and persistent MicroFS, application manager, script VM, native ELF
execution and a private writable data page.

## v1.5
- MicroFS v3 (16,383-byte files, 48 entries), non-destructive offline migration from v1/v2.
- Expanded editor, terminal-scoped file handles, ASCII text import.
- Freestanding memory fix integrated; bounded arena and string helpers.
- Existing trusted/restricted loaders unchanged.

## v1.7 — editor/Python stabilization
- Micro Edit 2.0: auto-indent for Python, manual dedent, visible indentation, bracketed paste and RAW toggle.
- Larger UART rings, overflow reporting, queued typeahead across service IPC.
- Python compile-only `pycheck`, filename/line metadata, 3071-byte output capture. Same MicroFS v3 disk format, same 12 protection domains.
- Full SDK/MicroPython/QEMU integration remains to be tested.

## v1.9.2
- Add protected filesystem calls and SDK file streams, plus host regression tests and example. Preserve MicroFS v3 and older SDK binaries.

## v1.9.3
- Opt-in hardware-FP SDK v2 builds; previous integer-only SDK targets remain compatible.
- Basic binary64 math and complex magnitude; bounded nearest-even `%f`/`%F` formatting.
- Explicit FPU access for trusted worker; save/reset/restore FPCR and FPSR around normal invocation.
- Math demo with actual file-stream writes; optional Picolibc 1.8.10 cross-build/archive-link preview.
- Host math, formatting, file-stream and loader tests. Full upstream build and QEMU execution pending.

## v1.9.5
- Fixed-layout MCC SDK template, actual MicroLibC calls, remainder operator, multiple recognized headers, in-guest ELF generation and regression coverage.

## v1.9.6
- SDK floating-point environment based on AArch64 FPCR/FPSR; host register-model tests.
- SDK wide strings, ASCII wide classification, C.UTF-8 locale and restartable UTF-8/16/32 conversion.
- New guest hardware/Unicode demo, exhaustive scalar round-trip host test.
- No disk, IPC, MCC ABI or MicroPython version changes.
- Partial C17 coverage; Picolibc and TinyCC ports remain unfinished.

## v1.9.9 — Native object linker
- Added MLD, an in-guest, fixed-address static linker for a bounded subset of AArch64 ELF64 ET_REL objects. Resolves cross-module symbols, selected MicroLibC exports and supported RELA relocations.
- New `ld` shell command, binary object import tools, two-module SDK demonstration and independent LLD relocation comparison.
- No disk format change. Existing MCC, SDK and Python workflows preserved. Full C17, TinyCC and Picolibc remain incomplete.

## 2.0 preview

- Native Micro Studio menu and optional QEMU GTK serial window.
- Safe offline disk preparation and blank-image staged installer recovery.
- Independent experimental upstream Picolibc SDK with OS adapters.
- Retain original loader and MicroFS v4 format. See V2-PREVIEW.md.
