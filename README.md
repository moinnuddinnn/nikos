# Micro-OS 2.0 Preview

**Start with [V2-PREVIEW.md](V2-PREVIEW.md).** The sections below preserve historical development notes and may describe earlier releases.

# Micro-OS v1.9.12-restart

**Start here: [RESTART.md](RESTART.md).** This release is based on v1.9.11. Historical documentation below describes the baseline.

# Micro-OS v1.9.11 — Standard input and upstream math probes

**Start here: [v1.9.11 release guide](docs-v1.9.11.md).** MicroFS v4 is unchanged; save and stop the old guest, then copy its disk once. File-backed stdin for newly built SDK v2 applications, conservative `rename`/`remove`, and optional upstream libm link probes. TinyCC and full C17 conformance remain unfinished.

---

# Micro-OS v1.9.10 — MicroFS v4 storage upgrade

**Start here: [v1.9.10 release guide](docs-v1.9.10.md).** This release changes the on-disk format. Run `sync` in the old guest, then stop QEMU, and migrate the old image using `python3 tools/microfs.py migrate ../micro-os-phase199/disk.img disk.img`. Do not copy the old disk directly. All historical instructions below refer to their original releases.

4096 entries, a 4 MiB shared packed arena with 256-byte allocation granularity, 32 MiB disk, variable-length CRC checkpoints, paged listings, offline export. File and IPC limits remain unchanged. This is still a RAM-backed checkpoint filesystem, not a disk-block filesystem with incremental commits. No C-library or compiler features are added.

---

# Micro-OS v1.9.9 — Native object linker

**Start here: [v1.9.9 release guide](docs-v1.9.9.md).** Prior release: [v1.9.8](docs-v1.9.8.md).

This release adds formatted input from strings and MicroFS files, standard streams (captured stdout/stderr and noninteractive stdin), pushback, positioning, integer output widths/precision, LP64 `<inttypes.h>` and more binary64 math functions. MicroFS v3, MCC, the existing SDK ABI and the twelve protection domains remain unchanged. Read the [C17 coverage audit](docs/c17-coverage.md) for remaining gaps. Picolibc and TinyCC remain incomplete; this is not full ISO C17.

## Previous release notes

# Micro-OS v1.9.7 — Advanced in-guest C compiler

**Start here: [v1.9.7 release guide](docs-v1.9.7.md).**

This release adds bounded integer arrays, user-defined nonrecursive helper functions with up to two arguments, ASCII character constants, and short-circuit logical expressions to MCC. All are compiled to native AArch64 instructions within Micro-OS. Helpers can call the existing MicroLibC dispatch functions. The disk format and SDK ABI are unchanged. Follow the linked guide for installation, expected output and test limitations. Full TinyCC, Picolibc and hosted ISO C17 support remain unfinished.

## Previous release notes

# Micro-OS v1.9.6 — Unicode and floating-point environment

**Start here for this release: [v1.9.6 release guide](docs-v1.9.6.md).**

This is a fixed-layout, in-guest native compilation milestone, not TinyCC, a general linker, or complete ISO C17. It preserves MicroFS v3, all 12 PDs and previous ELF formats. Close QEMU after `sync` in v1.9.4, copy the previous disk only if the destination does not exist, and reuse the pinned MicroPython checkout:

```sh
cp -n ../micro-os-phase194/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase194/third_party/micropython third_party/
make python-fetch
make check
make test
make test-compiler
make clean
make python-build
make
make run
```

The template is checked in as `src/mcc_template.h`; no extra network download or template rebuild is necessary. `make mcc-template` regenerates it using Clang/LLD and the current SDK sources. Run `make test-mcc-linked` after rebuilding it. Never modify the disk image from the host while QEMU runs.

## Guest smoke test

Create `/projects` if missing. Open `edit /projects/library.c` and type or paste `examples/mcc_library.c` (Ctrl+T RAW mode if needed). Ctrl+R saves, compiles and runs. Expected lines:

```
42
77
1
16
33
38
0
[SDK] exit status 0
```

Then `nativeexec /projects/library.elf 42` should output the same values except the last numeric line is `42`. `sync`, reboot and repeat. The generated file is about 8 KiB. If MicroFS's 48-entry limit is reached, remove an unneeded file after backing up the disk.

`cc /projects/library.c -o /projects/library.elf`, `crun /projects/library.c`, `runfile /projects/library.elf` and editor Ctrl+R all work through the existing paths. Sources with no header or only `#include <stdio.h>` retain legacy MCC ELF generation. The additional exact header lines below select the SDK-linked format. Include `stdio.h` as usual for the print operations.

| Header | Additional supported expressions / statements |
|---|---|
| stdlib.h | abs(int), rand(), srand(int) statement |
| ctype.h | toupper(int), tolower(int), isdigit(int), isalpha(int) |
| microos.h | mos_argument() |
| time.h | time(NULL), narrowed to signed 32-bit, -1 if unavailable/out of range |

Remainder `%` is now supported for both formats. All source expressions are still 32-bit integer expressions; no casts, pointers, character literals, general preprocessing, arrays, floating point, FILE streams, user functions, arbitrary external symbols, or archive/object input. Linked `printf`/`putchar` replay MCC's bounded output records after the function returns; they do not implement arbitrary printf format parsing in MCC. Output capacity and loop budget remain bounded. SDK binaries still execute in the trusted worker. They are not a security sandbox. The existing host SDK supports a broader set of C features than MCC. Picolibc and TinyCC remain unfinished upstream ports.

## Design

The SDK template is a genuine fixed-address two-PT_LOAD ELF with a 1920-byte aligned reserved code slot. On each compilation MCC copies the template and inserts its emitted instructions into the slot; the code is saved to MicroFS and loaded normally. No runtime relocations, general symbol resolution or host compilation of the user's source are involved. The generated code saves LR and live volatile registers around AAPCS64 calls to a prelinked dispatch function, which invokes actual MicroLibC functions. The wrapper uses a private stack scratch array and forwards the generated output records to linked stdio. The template contains only the functions it needs, not every library routine.

## Verification

Host regression suites, compiler instruction-model tests, actual host runtime adapter tests and SDK ELF validation passed. The combined test command timed out during the final runtime suite; the remaining runtime modes, runtime ELF check and compiler tests were run separately and passed. Modified OS sources were cross-compiled with Clang and substitute Microkit headers. The complete AArch64 instruction sequence plus linked runtime has not been run in QEMU here. No claims of C17 conformance or TinyCC/Picolibc integration are made.

## Previous release notes

# Micro-OS v1.9.4 — Application system runtime

## Quick start from v1.9.3

Save using `sync` and stop QEMU before copying the disk. The MicroFS v3 format is unchanged.

```sh
cp -n ../micro-os-phase193/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase193/third_party/micropython third_party/
make python-fetch
make check
make test
make test-compiler
make clean
make python-build
make
make sdk-runtime
python3 tools/microfs.py import disk.img build/sdk-runtime.elf /apps/sdk-runtime.elf
make run
```

The `/apps` directory must already exist. Keep QEMU stopped for disk import. Inside Micro-OS, execute `nativeexec /apps/sdk-runtime.elf 0`, then repeat with arguments 2, 3 and 1. Expected exit statuses are 0, 42, 23 and 1, respectively; the shell should remain responsive. The real clock should show the current UTC date/time. The host tests use a fake timestamp and x86-64 test-only context implementation. No actual Microkit SDK build or QEMU boot was available here.

See [runtime notes](docs/sdk-runtime.md). The previous optional Picolibc math integration is unchanged and unverified. This is not a complete hosted C17 implementation.

---

## Previous release documentation (v1.9.3)

# Micro-OS v1.9.3 — Floating-point SDK and Picolibc math preview

## Quick start (from v1.9.2)

Save with `sync`, stop QEMU, extract this project beside v1.9.2, then from this directory:

```sh
cp -n ../micro-os-phase192/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase192/third_party/micropython third_party/
make python-fetch
make check
make test
make test-compiler
make clean
make python-build
make
make sdk-math
python3 tools/microfs.py import disk.img build/sdk-math.elf /apps/sdk-math.elf
make run
```

The `/apps` and `/projects` directories must exist. Run `nativeexec /apps/sdk-math.elf 9`, then `cat /projects/math-results.txt`, `sync`, and reboot. The example overwrites math-results.txt. Close QEMU before importing. No filesystem migration is needed.

See [floating-point and upstream integration notes](docs/sdk-math.md) for limits, optional Picolibc build, tests and expected output. The tested standalone SDK uses the new `--float` flag; the optional upstream archive build has not been executed here. No full C17, POSIX, or in-guest linking claim is made.

---

## Previous release documentation (v1.9.2 and earlier)

## v1.9.2 quick start

1. Save and exit the old guest; copy the existing MicroFS v3 `disk.img` only once. No migration is needed.
2. Reuse the pinned MicroPython v1.26.1 source as in v1.9.1, then `make python-fetch`, `make check`, `make test`, `make test-compiler`, `make clean`, `make python-build`, `make`.
3. Run `make sdk-files` on Ubuntu. With QEMU closed, import the result using `python3 tools/microfs.py import disk.img build/sdk-files.elf /apps/sdk-files.elf`. The `/apps` directory must exist; check with the guest or the host inspector.
4. Boot with `make run`. Ensure `/projects` exists. Run `nativeexec /apps/sdk-files.elf 0`, then `cat /projects/sdk-results.txt`, `sync`, and reboot to verify the file. The demo overwrites `/projects/sdk-results.txt` each invocation.

The SDK now supplies unbuffered file streams, including fopen/fclose, fread/fwrite, fseek/ftell/rewind, fgetc/fputc, fgets/fputs, fprintf/vfprintf, feof/ferror/clearerr and fflush. The runner calls the filesystem using a synchronous Microkit protected procedure on channel 1 (server channel 2, priority 150 > 110), with a dedicated 4 KiB mailbox. One request transfers at most 512 bytes, with a dedicated eight-handle table. Data stays in filesystem RAM until explicit `sync`. The on-disk format remains MicroFS v3. This interface is for trusted SDK v2 programs, not a security sandbox or a full ISO C implementation. Old SDK programs continue to work on the new guest. New file-stream programs need v1.9.2 or later and are built using `tools/sdk_build_v2.py`, not MCC. No interactive stdin, standard stream objects, scanf, full printf formatting, locale support or general libc integration yet. File sizes remain 16383 bytes and ELF files at most 16380 bytes. See `docs/sdk-file-streams.md`.



This release extends v1.9, keeping MicroFS v3, MicroPython v1.26.1, MCC and legacy native apps compatible. It is not a complete C17 library or a general ELF loader.

## Upgrade

Save with `sync` in v1.9, shut down QEMU, extract beside the old project, then:

```sh
cp -n ../micro-os-phase19/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase19/third_party/micropython third_party/
make python-fetch
make check
make test
make test-compiler
make clean
make python-build
make
make sdk-globals
python3 tools/microfs.py import disk.img build/sdk-globals.elf /apps/sdk-globals.elf
make run
```

Import only while QEMU is stopped. In the guest:

```
nativeexec /apps/sdk-globals.elf 42
nativeexec /apps/sdk-globals.elf 9
sync
```

Expected first execution:

```
initial: counter=10 visits=0 selected=7
updated: counter=52 visits=1
sorted: 1 3 7 9
search: 7
[SDK] exit status 0
```

The next execution starts with the same initialized values and reports counter=19, visits=1. The application globals reset each invocation, not just each boot. The program file persists after sync; its in-memory state does not.

## SDK v2 details

`tools/sdk_build_v2.py` cross-compiles trusted freestanding C using Clang/LLD. It produces fixed-address AArch64 ET_EXEC with two PT_LOAD segments: RX at 0x040d0000 (entry 0x040d0100), RW at 0x040d4000 (16 KiB capacity). Initialized .data is copied and all remaining bytes including .bss are zeroed on each invocation. The native worker retains its 64 KiB stack and 64 KiB scratch/heap region. ABI uses the same numeric argument and x28 context as v1.9; native execution is synchronous. File size limit stays 16380 bytes including page alignment. ELF staging remains in the shared RX code mapping, so the initialized data template is also readable/executable there; the actual writable data mapping is non-executable and private to the worker. Not an untrusted-code sandbox, no dynamic address spaces, relocations, TLS, floating point, constructors, system calls or watchdog. Legacy `sdk_build.py` stays available.

New library functions: qsort (insertion sort), bsearch, strspn, strcspn, strpbrk, strcoll and strxfrm (C locale). No full ISO C library yet. MCC cannot link SDK applications. Next priority: file streams and a real service ABI, followed by an upstream libc port and compiler linking. No library conformance claims.

## Verification

`make test test-compiler` and Clang cross-compilation of 17 OS C sources with test Microkit headers passed. Tests verify ELF structure, malformed image rejection, initialized-data copy and zero fill, host execution of example, existing FS integration and regressions. Actual AArch64 guest execution, production SDK build and MicroPython rebuild were not performed in the packaging environment.

---

## Previous v1.9 documentation (historical)

# Micro-OS v1.9 — MicroLibC SDK bootstrap

Micro-OS v1.8's in-guest MCC compiler, MicroPython v1.26.1, editor, and MicroFS v3 are preserved. The new SDK uses Clang/LLD **on the host** to build trusted, freestanding C17-source programs linked with a small real C library. MCC is not yet capable of linking this library or compiling general C in the guest. This is not TinyCC, a full hosted C17 library, or a new process loader.

## Install

In v1.8, run `sync` and exit QEMU (Ctrl+A, then X). Extract v1.9 alongside the previous folder and SDK. From v1.9:

```sh
cp -n ../micro-os-phase18/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase18/third_party/micropython third_party/
make python-fetch
make check
make test test-compiler
make clean
make python-build
make
```

If the prior MicroPython checkout is unavailable, omit the copy and run `make python-fetch`. MicroFS v3 disk format is unchanged. A disk image and upstream MicroPython are not bundled. See docs/v1.8-README.md for the guest MCC workflow.

## Test the SDK

With QEMU **stopped**, install the supplied example (or rebuild it with `make sdk-demo` and use `build/sdk-demo.elf` instead):

```sh
python3 tools/microfs.py import disk.img examples/sdk-demo.elf /apps/sdk-demo.elf
make run
```

A previously initialized MicroFS v3 disk is required for host imports. If starting fresh, boot once, `sync`, exit QEMU, then import. The importer replaces an existing file with the same name; choose a new path to preserve it. Disk writes are independent of previous version's image.

In the guest:

```
nativeexec /apps/sdk-demo.elf 42
```

Expected (not yet verified in QEMU):

```
MicroLibC SDK: 13 bytes
parsed=42, hex=2a
sum=30, argument=42
upper=M
[SDK] exit status 0
```

Try a different argument, `nativeexec /apps/sdk-demo.elf 9`. `runfile /apps/sdk-demo.elf` uses argument 0. Old `elfrun`, `nativeexec` bundles, MCC `cc`, `crun`, and `.py` commands still work.

## Build your own SDK program

On Ubuntu, write a C file with `int main(void)` and use:

```sh
python3 tools/sdk_build.py examples/sdk_demo.c -o build/sdk-demo.elf
python3 tools/microfs.py import disk.img build/sdk-demo.elf /apps/sdk-demo.elf
```

Multiple C source arguments are accepted. All are built with Clang's `-ffixed-x28`, `-mgeneral-regs-only`, freestanding, hidden visibility and PIC options. Assembly startup saves/restores x28 and x30; x28 points to runner scratch memory. The `main` function returns its integer status to the runner. The executable must contain only linked RX code and read-only data; no writable global/static storage, TLS, GOT, constructors, or unresolved relocations. Code and rodata are linked at 128 and packaged in a single-segment ELF with the MS19 marker. The ELF is not a Linux executable. Use trusted sources only.

SDK code max 16,380 bytes (16 KiB mapped RX in worker, RW in terminal). Legacy trusted and MCC images remain limited to 2,048 bytes. Larger raw files use the existing MicroFS edit buffer for transport; disk layout is unchanged. The runner has a 64 KiB stack and 64 KiB cleared scratch arena, with 896 bytes of captured output and approximately 63 KiB heap. Memory is reset on every job. No watchdog, process-level restart, or safe sandbox for hostile native code; a fault can quarantine the worker until reboot. Output is ASCII-filtered at the runner, not a live terminal stream. No file or hardware capabilities are exposed to SDK apps.

## Implemented library subset

- `<string.h>`: memcpy, memmove, memset, memcmp, memchr, strlen, strcmp, strncmp, strcpy, strncpy, strcat, strncat, strchr, strrchr, strstr.
- `<stdlib.h>`: malloc, calloc, realloc, free, abs, labs, strtol, strtoul, atoi. Zero-size allocation returns null; heap is bounded and single-threaded. `errno` is per invocation.
- `<ctype.h>`: ASCII C-locale classification and case conversion.
- `<stdio.h>`: putchar, puts, printf, vprintf, snprintf, vsnprintf. Supported conversions: d/i/u/x/X/o/c/s/%% with l/ll/z integer lengths. No width, precision, flags, floats or FILE streams. Unsupported conversions return -1. Console output is bounded.
- `<errno.h>`: basic error constants and errno storage. `<microos.h>`: `mos_argument()` for the 0..10000 job argument.
- Compiler-provided freestanding headers (e.g. stdint.h, stddef.h, stdarg.h) are not supplied by this library. Missing standard APIs are deliberately not advertised.

See docs/libc-roadmap.md for the proposed full-library milestone. No ISO C conformance claim.

## Testing

`make test test-compiler` passed in the delivery environment: existing regression suites, SDK host tests, cross-linking the sample using actual Clang/LLD, `readelf`, and simulated MicroFS import-to-runner IPC. All 17 OS C translation units cross-compiled using Clang with substitute Microkit headers; XML map spans checked. These do not establish real guest execution. Full Microkit SDK build, upstream MicroPython build, GCC cross-link and QEMU run are unverified here.
