# Micro-OS v1.9.11 — Standard input and upstream library integration groundwork

## Upgrade

Run `sync` in v1.9.10, stop QEMU, and extract this release. MicroFS v4 and all existing ELF formats are unchanged. No migration is required. In the extracted project:

```sh
cp -n ../micro-os-phase1910/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase1910/third_party/micropython third_party/
make python-fetch
make check
make test-sdk-stdin
make test
make test-compiler
make clean
make python-build
make
make sdk-stdin
python3 tools/microfs.py import disk.img build/sdk-stdin.elf /apps/sdk-stdin.elf
make run
```

Never run the offline importer while QEMU is running. If the old disk was never synced, save it first. The example is also supplied as `examples/sdk-stdin.elf`.

## Guest demonstration

Create `/projects` if absent. These commands run inside Micro-OS:

```
write /projects/input.txt 12 30 hello
nativeexec /apps/sdk-stdin.elf 0 < /projects/input.txt
cat /projects/in-report.txt
sync
```

Expected application output for exactly those bytes (no newline in `write` data):

```
sum=42 word=hello
remaining bytes=0
Redirected standard input and file management OK
[SDK] exit status 0
```

The report contains `sum=42` followed by a newline. The demo replaces its previous report and creates a temporary file under `/projects`. Use a dedicated test directory or avoid running it if those demo filenames contain data you want to preserve.

Try `nativeexec /apps/sdk-stdin.elf 0 < /projects/nonexistent.txt` to verify that a missing input file is rejected before application execution. Without a redirection, `stdin` is EOF as before. With redirection, one of the eight SDK file handles is reserved for the input. It is read-only and released by the runner's existing per-job handle reset on normal completion. A faulted runner is still quarantined until reboot.

## Design and compatibility

The terminal accepts `nativeexec PATH [0..10000] [< /absolute/path]`. It validates the supported SDK v2 ELF format and forwards the input path in the existing application mailbox. The trusted runner opens the file through its dedicated protected filesystem call, sets a new field appended to the reserved SDK context, and runs the program. Existing ABI fields and the heap offset are unchanged. New SDK code reads the file using the existing synchronous MicroFS calls, including multi-chunk reads, EOF, pushback and formatted scanning. Older SDK binaries still run but need recompilation to read redirected stdin. MCC and MLD's existing checked-in runtime templates are unchanged, and do not expose the new functions. No interactive keyboard input, pipes, stdout redirection, or general process management are implemented.

`rename()` and `remove()` operate on closed ordinary files; directory operations are intentionally unsupported. Rename refuses to overwrite an existing target, returning EEXIST, and both operations refuse files currently open by the shell or SDK (EBUSY). Changes are in filesystem RAM until `sync`. No POSIX atomic replacement semantics are claimed.

## Optional upstream libm integration

Picolibc 1.8.10 is still the selected candidate. `make pico-fetch` and `make pico-build` use the existing pinned source and cross-file with x28 reserved and TLS disabled. The source was not downloadable in the release environment. No upstream binary is bundled. On Ubuntu, install `git meson ninja-build gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu clang lld`, then run:

```sh
make pico-fetch
make pico-build
make pico-probes
```

`pico-probes` builds separate `build/pico-probes/{sin,cos,tan,exp,log,log10,pow,atan,asin,acos,atan2}.elf` files using the archive(s) under `build/pico-install` only. It uses the actual SDK linker and checks that the linked symbol exists. Each app tests one representative numerical value and prints `<name>: OK` only if the result is within an absolute tolerance of 1e-12. Link failures are reported per probe; no stale ELF is retained. This avoids requiring all math functions to fit the 16 KiB arena simultaneously. An archive build and these tests are necessary but not sufficient for C17 conformance. Import a successfully linked probe with QEMU closed and execute it under the trusted runner. Do not use arbitrary Linux libc archives. The SDK currently uses its own headers, file streams, allocator, startup and ABI; this is a math-only upstream integration path.

## Verification in the release environment

Passed: `make test-sdk-stdin` (host tests against actual MicroFS protected handler; loader accepts new AArch64 demo), `make test-integration test-apps test-sdk-files test-sdk-stdio test-mld test-mcc-linked test-compiler` (selected regressions including the v4 storage stress tests). Modified runner, terminal and filesystem cross-compiled with Clang and test headers. All eleven upstream probe C sources cross-compiled; missing upstream archives cause an explicit error. No full production SDK/QEMU boot or upstream Picolibc/TinyCC build was performed here. Full `make test` remains recommended on Ubuntu.

## Remaining v2.0 release gates

Full upstream C-library and compiler integration are not complete. Interactive stdin requires console input ownership, cancellation and fault-safe scheduling; general C compilation requires TinyCC or another mature compiler and expanded executable capacity; full math, float scanning, formatting, wide I/O and the C17 audit remain. See `docs/c17-coverage.md`. The guest continues to run trusted applications in preallocated PDs, not dynamically created processes.
