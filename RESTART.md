# Micro-OS v1.9.12-restart

This is a fresh branch of v1.9.11, not a patch on the earlier v1.9.12. The guest code, filesystem format, original MS20 SDK ELF loader, memory mappings, and normal QEMU invocation are unchanged apart from the version banner. Only the expanded math declarations, optional real-only tgmath header, and new host-side staged testing tool are added. The previous scanset changes, compact/extended ELF formats and automated serial runner are deliberately not included. The two binary128 long-double probes are deferred, not counted as passes.

## Setup (Ubuntu, with QEMU stopped)

Keep old directories and disks as backups. Extract this directory alongside phase1911. From this new directory:

```
cp -n ../micro-os-phase1911/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase1911/third_party/micropython third_party/
cp -a ../micro-os-phase1911/third_party/picolibc third_party/
make python-fetch
make pico-fetch
make check
make python-build
make
make run
```

Check the boot, `version`, and `nativeexec /apps/pico-sin.elf 0` (if it exists on the saved baseline disk). `sync` then exit QEMU (Ctrl+A then X). No migration needed. Do not use `make reset-disk`.

## Stage 1: smoke

```
make pico-build
make pico-smoke
python3 tools/pico_restart.py install smoke disk.img pico-smoke.img
make run DISK_IMAGE=pico-smoke.img
```

The installer refuses to overwrite an existing destination and never edits the source disk. Use a new destination filename if repeating the test. Keep QEMU closed during host imports. Wait until the filesystem restore message appears, then enter one command at a time:

```
nativeexec /pico-restart/sin.elf 0
nativeexec /pico-restart/cos.elf 0
nativeexec /pico-restart/log.elf 0
```

Each must print its name followed by `: OK` and `[SDK] exit status 0`. A link pass is not a guest pass. Stop on the first unexpected output and record the exact command and response.

## Later stages (only after smoke passes)

With QEMU closed, `make pico-core` builds the 11 core probes. `python3 tools/pico_restart.py install core disk.img pico-core.img` creates a separate test disk. `make run DISK_IMAGE=pico-core.img` boots it. Read `build/pico-restart/core/guest-commands.txt` for manual commands. Similarly, `make pico-all` builds all 39 float/double probes; install with `python3 tools/pico_restart.py install all disk.img pico-all.img`. The host commands and manifest are under `build/pico-restart/all/`. The original MS20 loader still limits size to 16380 bytes; an unexpected size/link failure is reported and prevents installing an incomplete stage. The 39 probes previously linked in the old compact layout, not necessarily in this original padded layout.

## Verification and remaining gaps

`make test-pico-restart` compiles all 39 sources and checks the requested unresolved symbols. A synthetic archive exercises the smoke build, actual C ELF validator, filesystem import, unchanged source disk and rejection of modified probes. It does not test upstream math correctness. `make test-apps test-integration test-sdk-stdin` also passed in the development environment, with simulated IPC. Actual upstream archives, QEMU, and Microkit SDK are not installed in that environment; production guest testing remains necessary. Full C17, interactive stdin, long-double mathematics and TinyCC remain unfinished.
