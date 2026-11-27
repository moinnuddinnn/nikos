# Micro-OS v1.3 — MicroFS v2 and direct binary deployment

C / seL4 Microkit 2.4.0 / QEMU AArch64. Builds on the eleven-PD v1.2 prototype.

## Upgrade (QEMU must be closed)

In v1.2, run `sync` if necessary, then exit QEMU (Ctrl+A, X). From this new
project directory, run:

```sh
python3 tools/microfs.py migrate ../micro-os-phase12/disk.img disk.img
python3 tools/microfs.py inspect disk.img
```

Migration selects the latest valid legacy CRC checkpoint and converts the 48
node entries to the new format. It refuses to replace an existing destination.
The original disk is untouched; legacy sectors 0–65 are also retained in the
new disk. **Do not simply copy the old disk and boot v1.3**: the guest reads v2
checkpoints only. For a clean start, omit migration, run `make run`, then `sync`
inside the guest before offline import. A v1.2 guest cannot read v2 changes.

```sh
sudo apt install clang lld # if not already installed
make check
make test
make test-compiler
make
```

## Deploy a C executable without copying any Base64

With QEMU closed, from the v1.3 project folder:

```sh
python3 tools/make_trusted_elf.py examples/series.c --output series-native.elf --value 12
python3 tools/microfs.py import disk.img series-native.elf /apps/series-native.elf
python3 tools/microfs.py inspect disk.img
make run
```

The compiler tool still prints old-format bundle commands; ignore them when
using offline import. In Micro-OS:

```
ls /apps
hexview /apps/series-native.elf
nativeexec /apps/series-native.elf 12
```

Expected: `trusted C returned 650; scratch[0]=650`. Existing v1.2 MOS12 bundles
and the restricted `elfrun`/script `exec` commands still work. Only `nativeexec`
accepts raw binary ELF files. It accepts trusted freestanding C programs in
our existing compact single-segment ELF layout, at most 2048 bytes, not
arbitrary Linux executables. Imported files are marked binary.

## Binary filesystem commands

```
hexwrite /apps/sample.bin 00017fff00
hexappend /apps/sample.bin 80ff
hexview /apps/sample.bin
sync
```

Expected hex: `00 01 7f ff 00 80 ff`. `cat` rejects binary files. `hexview`
shows the first 256 bytes; `cat` shows at most 900 text bytes. Each write or
append still has a 255-character command payload limit. For big files, use
`hexappend` in chunks or the offline importer. Files hold up to 4095 data
bytes, with 48 node slots (including directories/root). This is a fixed-slot
filesystem, not a dynamically allocated block filesystem.

## Disk format

v2 checkpoint A begins at sector 128, B at 517, 388 payload sectors per slot.
Each holds a 198340-byte little-endian state (48 x 4132-byte nodes + current
directory index), CRC-32 protected. The header is written last; older v1
sectors are untouched. `sync` writes a full checkpoint (~194 KiB), so it may
be slower. No production durability claim: there is no journal or explicit
VirtIO flush implementation. Keep backups.

**Stop QEMU before all host disk operations.** The offline tool writes a new
checkpoint into an atomically replaced host disk file. Concurrent QEMU access
can lose writes. It refuses oversize files and invalid destinations; import
replaces a same-name file, creates missing parent directories, and preserves
other entries. No automatic conversion from v1 happens inside the guest.

## Fault handling

The app manager now calls `microkit_pd_stop(child)` before returning false from
the child fault handler. This is intended to cancel the outstanding fault IPC
and avoid the v1.2 reply-object warning. Verify on actual QEMU; host tests
cannot reproduce the seL4 MCS reply-object lifecycle. Faulted trusted worker
remains quarantined until reboot. Save first and import/run the fault example
if testing. Infinite loops can still block the shell.

## Tests and boundaries

`make test` exercises actual filesystem and terminal C with simulated IPC,
legacy migration and binary import in Python, cross-format restoration by the
C filesystem, VirtIO mock MMIO, apps, VM, restricted ELF, queued console IPC,
and trusted ELF dispatch/fault handling. `make test-compiler` checks older
compiler examples. No full Microkit SDK or QEMU boot was available when this
package was prepared; all C files were compiled to AArch64 objects with Clang
and stub Microkit headers. Real build and boot remain your integration test.

Future: allocated blocks, larger/multi-segment ELF, proper process ABI, timer
and watchdog, then dynamic process and capability management.
