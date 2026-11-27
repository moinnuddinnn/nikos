# Micro-OS v1.9.8 — standard I/O and mathematical library expansion

This release builds on v1.9.7. The disk format (MicroFS v3), Microkit system configuration, twelve protection domains, pinned MicroPython v1.26.1, existing native ABI and MCC's checked-in runtime template remain unchanged. This is not full ISO C17, a full Picolibc port or a TinyCC port.

## Upgrade

In the previous guest run `sync`, then close QEMU with Ctrl+A followed by X. In Ubuntu:

```sh
cd ~/andros
unzip ~/Downloads/micro-os-phase198.zip
cd micro-os-phase198
cp -n ../micro-os-phase197/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase197/third_party/micropython third_party/
make python-fetch
make check
make test-sdk-stdio
make test test-compiler
make clean
make python-build
make
make sdk-stdio sdk-math-extra
```

If v1.9.7 was not installed, copy the disk and MicroPython checkout from the last working release (e.g. phase196); the formats are compatible. Copy only once. Keep the previous disk as a backup. Never run the importer while QEMU is running. MicroFS still supports only 48 entries, including directories; if you have exhausted the slots, use `fsinfo` and back up your disk before choosing unused files to remove.

Install the two applications with QEMU closed (the importer requires existing `/apps` and `/projects` directories for these experiments):

```sh
python3 tools/microfs.py import disk.img build/sdk-stdio.elf /apps/sdk-stdio.elf
python3 tools/microfs.py import disk.img build/sdk-math-extra.elf /apps/sdk-math-extra.elf
make run
```

Identical build commands were exercised locally; binary copies are in `examples/` if you need to compare against a known build. These are SDK applications, compiled on Ubuntu and run in the trusted guest worker. MCC itself is unchanged; it does not yet compile pointer-heavy source or link these new interfaces. Do not regenerate the checked-in MCC template for this release.

## Experiment 1: formatted input/output

Run `nativeexec /apps/sdk-stdio.elf 0`. Expected (spacing matters):

```text
Ada      +042 0x002a
Alan     -007 0x00ff
parsed=17 code=42
standard streams OK
int64=9223372036854775807
Formatted input and output OK
[SDK] exit status 0
```

The demo writes `/projects/records.txt`, rewinds it, reads two records using `fscanf`, parses a string with `sscanf`, uses standard output and error streams, and checks that stdin reports EOF. It also reads and prints the largest signed 64-bit integer using `<inttypes.h>` macros. It replaces the demo file on each invocation.

```text
micro-os> cat /projects/records.txt
Ada 42 2a
Alan -7 ff
```

`sync` to commit the result. Stop and restart QEMU, then `cat /projects/records.txt` before rerunning the demo to verify persistence.

## Experiment 2: mathematical extensions

Run `nativeexec /apps/sdk-math-extra.elf 0`. Expected:

```text
whole=12.00 fraction=0.75
mantissa=0.796875 exponent=4
reconstructed=12.75
remainder=0.25
min=2.00 max=12.75
Math extensions OK
[SDK] exit status 0
```

The SDK adds `fmin`, `fmax`, `fdim`, `modf`, `frexp`, `scalbn`, `ldexp`, `nextafter`, `fmod`. These binary64 bootstrap implementations were compared to reference results; IEEE exception behavior, nondefault rounding and all edge-case conformance are not guaranteed. The old `--float` option is required for hardware FP. Picolibc is still an optional, unverified math-archive experiment.

## Interfaces and limitations

- `sscanf`, `fscanf` and va_list variants accept `%d`, `%i`, `%u`, `%o`, `%x`, `%X`, `%c`, `%s`, `%n`, `%%`, assignment suppression, integer length modifiers `hh`, `h`, `l`, `ll`, `z`, `j`, and field widths. Always specify a field width for `%s` (or ensure enough storage). Float input, scansets, pointers, wide character input and `t` input length are unsupported. Overflow is rejected rather than silently wrapped. `scanf` and `vscanf` are wrappers for noninteractive `stdin`.
- Standard streams exist in SDK ABI v2. `stdout` and `stderr` use the same bounded 896-byte output buffer and `stdin` reports EOF, except for a pushed-back byte. They do not directly control the UART. Closing or seeking standard streams is unsupported. File stream pushback supports one byte. `fgetpos`/`fsetpos` use byte offsets; no stream orientation/multibyte state. File operations remain unbuffered and disk persistence still requires `sync`.
- `printf`, `fprintf`, `snprintf` and variants support integer flags, field widths, precision, `*` width/precision, pointer output, `%n`, and more integer length modifiers. Width and integer precision are capped at 16383. Binary64 fixed decimal `%f` retains the 12-digit, magnitude <2^63 and round-to-nearest restrictions; no `%e`, `%g`, `%a`, long-double formatting, wide formatting or full locale semantics. `sprintf` is inherently unbounded; prefer `snprintf`.
- `<inttypes.h>` supplies PRI/SCN macros for supported LP64 Clang AArch64 and GCC host widths, `imaxabs`, `imaxdiv`, narrow and wide max-width integer conversions. Wide numeric parsing is C-locale only. `stdlib.h` adds `llabs`, `div`, `ldiv`, `lldiv`, `atol`, `atoll`, `strtoll`, `strtoull`.
- Application ELF and text file limits remain unchanged. The SDK code and data are preallocated; applications are trusted, not untrusted processes. No general linker, full C17 compiler, or interactive stdin has been added.

## Optional upstream math library

The existing `make pico-fetch`, `make pico-build`, `make sdk-pico-math` build path still targets Picolibc 1.8.10. It selects archives installed by its own build, not Ubuntu libc. Picolibc has freestanding, TLS and single-thread configuration options (https://sources.debian.org/src/picolibc/1.8.10-2/meson_options.txt). The source could not be fetched in the release build environment (DNS resolution failed), so no upstream archive or binary is supplied, and no upstream compilation or conformance is claimed. Large libm routines may exceed the executable size limit or require compiler runtime helpers. Run this separately only after the baseline demos succeed; report actual build errors. Do not mix arbitrary host libc archives with the SDK.

## Verification

`make test test-compiler` exited 0 in the release environment. `make test-sdk-stdio` separately passed after the final changes, exercising real MicroLibC and the MicroFS handler via simulated IPC. Tests compare the new binary64 math routines to Python math for more than 2,000 bit patterns. `sdk-stdio.elf` (12304 bytes) and `sdk-math-extra.elf` (8208 bytes) were compiled with Clang/LLD and accepted by the actual ELF validator. Host tests are not an AArch64 execution test. QEMU, the production Microkit SDK, and upstream MicroPython/Picolibc were not available in the release environment; the full guest build and execution are pending.

See [C17 coverage audit](docs/c17-coverage.md) before making any completeness claims.
