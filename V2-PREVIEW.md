# Micro-OS 2.0 Preview — stable base + Micro Studio + upstream libc port

This is a source release based on v1.9.12-restart (the v1.9.11 memory mappings and original native loader), not an upgrade of the failed extended-ELF/automated-test build. Existing MicroFS v4 disks and old native applications remain supported. The new UI does not depend on Picolibc or a new driver. Full C17 conformance has NOT been achieved.

## Quick start (Ubuntu, QEMU AArch64, Microkit 2.4.0)

1. Stop all QEMU instances using your disks. Extract this archive into `~/andros/micro-os-v2-preview`. Keep the old projects and disks.
2. `mkdir -p third_party`; copy `../micro-os-phase1911/third_party/micropython` into `third_party/` if available, otherwise use `make python-fetch` to fetch the pinned v1.26.1. `make python-fetch` verifies the version too.
3. Preserve your old filesystem using `python3 tools/microfs.py prepare disk.img --source ../micro-os-phase1911/disk.img` (choose a newer known-good image instead if desired). This creates a new disk, never overwrites the original. If no valid old image is available, omit `--source` to create a fresh disk with sample C and Python projects. Invalid nonblank images are deliberately refused: do not overwrite them. A 32 MiB blank source image can safely be initialized in a new copy.
4. `make check`, `make`, `make run`. `make` builds MicroPython when its pinned source is present. `make run` initializes a new missing disk automatically. No Picolibc build required.
5. In the guest type `studio`. Numbered menu selections reuse the original command dispatcher: browse projects, edit, run, show storage/processes, save, browse apps, mkdir, browse any directory. `m` redraws the menu; `0` exits it. Normal shell commands remain usable. Editor Ctrl+R saves and runs source, Ctrl+S saves to RAM, Ctrl+X exits; `sync` persists RAM to disk. On a fresh disk choose 3 then `/projects/hello.py` or `/projects/hello.c`.
6. Optionally `make run-ui` instead of `make run` to display the serial TUI in a QEMU GTK window (requires a GUI-enabled QEMU installation). If the serial console is not selected, switch to the serial console tab. Save with `sync` before closing the window. This is not a native framebuffer desktop; there is no mouse or VirtIO GPU driver in this release.

## Fix for the checkpoint error

The staged installer now accepts a completely blank 32 MiB disk by initializing only the disposable destination. It also handles valid legacy v1-v3 snapshots using the existing migration logic. Damaged/nonblank unknown disks are rejected, never silently cleared. `prepare` can be used independently of any upstream library. It refuses existing destinations. All offline operations require QEMU to be stopped.

## Upstream C library (optional experimental port)

The original MicroLibC remains the default and is used by MCC/MLD. `make pico-build` and `make pico-smoke` still build the previous verified-style math bridge. `python3 tools/pico_restart.py install smoke disk.img pico-smoke.img` makes a disposable test disk; `make run DISK_IMAGE=pico-smoke.img` boots it. Manually run each command in the installer output. Do not use the old serial audit runner. The 39 float/double probes remain available in staged builds. The two binary128 probes and extended loader are deferred; old failed patches must not be copied over this tree.

A new independent Picolibc SDK backend uses Picolibc's own headers, libc, libm, stdio, allocator, and setjmp/exit implementation. It adapts open/close/read/write/lseek, a bounded sbrk heap, file-backed stdin, console output, time, rename/remove, and _exit to Micro-OS. It avoids incompatible FILE objects by not linking the existing MicroLibC into upstream-only applications. It uses the existing AArch64 libgcc archive. Upstream setup installs under `build/pico-full-install` including specs files; it does not intentionally install into the host compiler's directories.

With QEMU stopped, copy the pinned Picolibc source from your prior working directory or `make pico-fetch`. Install meson, ninja-build and the AArch64 GCC/binutils plus Clang/LLD. Then:

```
make pico-full-build
make pico-full-demo
python3 tools/microfs.py import disk.img build/pico-full-demo.elf /apps/pico-full.elf
make run
```

In guest: `nativeexec /apps/pico-full.elf 0`. Expected only if real linking/execution succeeds: `Picolibc`, `Picolibc file I/O OK`, `[SDK] exit status 0`. The program creates `/projects/pico.txt`. This upstream SDK path has NOT been compiled against real Picolibc here: upstream source downloads and the production SDK/QEMU are unavailable in this environment. A link error is not an OS boot failure. The host adapter test uses a mock filesystem transport; it is not a Picolibc integration test.

Custom upstream application: `python3 tools/pico_sdk.py app my.c -o build/my.elf`. It is still host compiled; in-guest MCC is not a general C compiler. Upstream ELF is limited to original 16 KiB code/data mappings and 16,380-byte executable file. Some large functions or combined applications may exceed these limits. No interactive stdin, TLS, true threads, full POSIX, dynamic linker, complete C17 conformance, or native graphical desktop yet. The remaining mathematical, stdio, locale and termination semantics need actual upstream/guest tests. `fstat` supplies basic type metadata only; `O_EXCL` is rejected rather than silently approximated. The native runner is trusted, not a sandbox for hostile code.

## Local checks

`make test-v20` checks blank/corrupt disk handling, preservation and the upstream adapter with a fake transport. `make test-integration` exercises the real filesystem and terminal C code with simulated Microkit IPC, including the studio menu and freshly initialized disk. `make test-pico-restart` validates math source compilation and smoke install using a synthetic archive. Other regression targets are unchanged. Production Microkit/QEMU boot and actual Picolibc SDK execution must be verified on Ubuntu. No claim of full C library completion.
