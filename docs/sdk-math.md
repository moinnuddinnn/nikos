# v1.9.3 floating-point SDK

The working v1.9.2 OS and MicroFS v3 format are preserved. SDK v2 programs can now opt into AArch64 FP/SIMD code generation with `tools/sdk_build_v2.py --float`. Integer-only SDK builds remain unchanged. The trusted runner explicitly requests FPU access in Microkit XML and resets FPCR/FPSR on entry, restoring them after normal return. This is a preallocated trusted runner, not a security sandbox for arbitrary machine code. MCC still cannot compile floating-point code or link the SDK internally.

## Standalone math and formatted output

`make sdk-math` builds `examples/sdk_math.c`. `make test-sdk-math` tests actual host C code and the production ELF validator, not guest execution. On the guest, `nativeexec /apps/sdk-math.elf 9` should produce:

```
sqrt(2)=1.4142135624
1/3=0.3333333333
magnitude=5.00
floor=-3 ceil=-2
argument root=3.000000
[SDK] exit status 0
```

`cat /projects/math-results.txt` should show:

```
sqrt(1)=1.000000
sqrt(2)=1.414214
sqrt(3)=1.732051
sqrt(4)=2.000000
```

`sync` makes the new file persistent. The math bootstrap includes `sqrt`, `fabs`, `copysign`, `trunc`, `floor`, `ceil`, `round`, `hypot`, `creal`, `cimag`, `cabs`, and basic classification macros. Square root uses actual hardware instructions. `hypot` is a scaled elementary implementation, not a correctly-rounded production libm. The bootstrap is not ISO C17 math-conformant (including math error/exception behavior).

The optional fixed-point formatter supports `%f`, `%F`, `%lf`, default six fractional digits and explicit precision 0..12, absolute finite magnitude less than 2^63, signed zero, infinity and NaN. It rounds binary64 using integer arithmetic to nearest/even and does not yet follow alternate FP rounding modes. Other flags, widths, exponential/general/hex float formatting, long double and `scanf` remain unsupported. Errors return -1 rather than overflow. Host tests compare many random binary64 values to reference formatting and exercise real MicroFS file writes. The `--float` SDK code is linked with the same 16,380-byte ELF ceiling, existing 16 KiB RX and RW regions and 64 KiB runtime/stack. No new filesystem format.

## Optional upstream Picolibc math preview (not required for boot)

Upstream: https://github.com/picolibc/picolibc , pinned tag 1.8.10. Build documentation: https://github.com/picolibc/picolibc/blob/1.8.10/doc/build.md . No upstream source or archive is redistributed in this ZIP. Build the upstream library on Ubuntu with:

```sh
sudo apt install git meson ninja-build gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu
make pico-fetch
make pico-build
make sdk-pico-math
```

Run after `make clean` (which removes the upstream build and installation), and do not run clean again until the demo is imported. The source checkout stays under third_party. The supplied cross file reserves x28 (the SDK context pointer); the Meson configuration disables TLS, startup and semihosting and requests IEEE math without errno. `tools/pico_math.py` locates archives only under its own install prefix; some Picolibc builds put math in libc.a. The SDK linker uses only needed archive objects and retains MicroLibC for allocation, formatting, filesystem and startup. It rejects unsupported sections or images beyond the size limit. This is a math-only integration path, not full Picolibc replacement. The optional upstream build/link is unverified; if dependencies, TLS, ABI, GOT or size checks fail, do not bypass the loader or substitute Linux glibc. Send the first build error for diagnosis. The standalone demo does not depend on upstream Picolibc.

If the optional link succeeds, close QEMU, import `build/sdk-pico-math.elf` to `/apps/sdk-pico-math.elf`, boot, and run `nativeexec /apps/sdk-pico-math.elf 0`. Expected sine/cosine/log lines are 0.8414709848, 0.5403023059, 2.3025850930, respectively. These are expected results, not observed guest output.

## Remaining C17 work

Full libm, complex and generic math, FP environment, numeric conversions, standard streams and input/scanf, time, locale/multibyte/wide chars, signals, assertions and termination, setjmp, compiler header audits, and optional threads/atomics require implementation or upstream porting and guest verification. A complete library is not achieved merely by linking a few upstream functions. POSIX is separate. For TinyCC we also need a proper target/runtime/linker integration and likely larger executables than the current 16 KiB file limit.
