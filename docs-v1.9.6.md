# Micro-OS v1.9.6 — Unicode and floating-point environment

Upgrade from v1.9.5: stop QEMU after `sync`, extract this release as a sibling, copy the disk once with `cp -n ../micro-os-phase195/disk.img disk.img`, and copy the pinned MicroPython checkout into `third_party/`. Run `make python-fetch`, `make check`, `make test-sdk-unicode`, `make test`, `make test-compiler`, `make clean`, `make python-build`, `make`. The disk format and protection-domain configuration are unchanged. The existing MCC template is retained for compatibility; it does not expose the new APIs.

With QEMU stopped, run:

```
make sdk-unicode
python3 tools/microfs.py import disk.img build/sdk-unicode.elf /apps/sdk-unicode.elf
make run
```

In Micro-OS: `nativeexec /apps/sdk-unicode.elf 0`.

Expected output:

```
wide length=3; code points=41 20ac 1f600
UTF-16 pair=d83d de00
hardware rounding and divide-by-zero flag OK
Unicode and floating-point environment OK
[SDK] exit status 0
```

The sample uses explicit AArch64 floating-point instructions to test the runtime rounding mode and divide-by-zero status flag independently of compiler optimization assumptions. `--float` is required for SDK programs using `<fenv.h>`. The implementation accesses FPCR and FPSR and implements nontrapping exceptions by setting cumulative flags; trap delivery is not supported. The runner already resets FP state at invocation and restores its original state on normal return.

`<wchar.h>` provides wide string/memory operations and restartable multibyte conversion; `<uchar.h>` provides UTF-16/UTF-32 conversions, including surrogate pairs. Select `setlocale(LC_ALL, "C.UTF-8")` for UTF-8 conversions; C locale remains ASCII. `MB_CUR_MAX` reflects the selected character locale. `wctype.h` classification and case conversion are ASCII-only, even in the UTF-8 locale. Unicode collation, wide streams and formatted wide IO are absent. Existing editor and console remain ASCII-only; use numeric code points to display results or store encoded bytes through binary file streams. Do not call `setlocale` while a conversion is incomplete.

## Test evidence and release boundary

- Host Unicode tests cover all 1,112,064 valid Unicode scalar values, one-byte incremental decoding, invalid/overlong encodings, surrogate boundaries, locale, string and conversion operations.
- Floating environment host tests use a simulated FPCR/FPSR register pair, not actual ARM hardware.
- AArch64 guest demo linked with Clang/LLD (8231 bytes), accepted by the production ELF validator. Guest execution still required.
- Previous host regression suites passed; the combined invocation timed out late in runtime tests, and remaining targets were executed separately.
- No complete Microkit SDK build, MicroPython rebuild, or QEMU execution was performed in the packaging environment.

## C17 coverage: not complete

`fenv.h`: nontrapping rounding modes, flags, environment save/restore implemented; actual target test pending. `uchar.h`: conversion functions implemented, not formal conformance. `wchar.h` and `wctype.h`: partial, as above. `stdio.h`: missing interactive input, scanf family, complete formatting, stream orientation, standard streams and other operations. `math.h` and `complex.h`: partial. `tgmath.h`: not implemented. Remaining library gaps include long-double ABI/runtime, complete mathematical functions, locale/wide I/O, and optional threading support. Upstream Picolibc math path remains experimental; TinyCC and arbitrary in-guest library linking are not integrated. All new interfaces in this release are for the host-built SDK, not MCC. Do not claim hosted ISO C17 conformance until the required interfaces and behaviors have been audited and tested.
