# Micro-OS v1.9.10 — Storage upgrade

## Install

1. In v1.9.9, `sync`, then exit QEMU. Keep the original disk and directory.
2. Extract this archive into `~/andros/micro-os-phase1910` and enter it.
3. `python3 tools/microfs.py migrate ../micro-os-phase199/disk.img disk.img` (destination must not exist).
4. `python3 tools/microfs.py inspect disk.img`; verify files and generation.
5. Reuse pinned MicroPython: `mkdir -p third_party; cp -a ../micro-os-phase199/third_party/micropython third_party/; make python-fetch` (or fetch if absent).
6. `make check; make test-integration; make test; make test-compiler` (test commands do not need a guest disk).
7. `make clean; make python-build; make; make run`.

## Guest checks

`fsinfo` shows 4096 entries, free entries and bytes allocated in the arena.
`ls /apps` lists the first page. If it prints `... more: ls <path> N`, type `ls /apps N` with that integer. The index is a node ID, not an ordinal; a directory modification can change results between pages. `touch`, `mkdir`, `rm`, `rmdir`, `cp`, `mv`, editor, SDK file operations, MCC and MLD retain their original semantics. `sync` still persists changes explicitly.

Try `mkdir /storage-test`, `write /storage-test/first.txt hello`, `cp /storage-test/first.txt /storage-test/second.txt`, `rm /storage-test/first.txt`, `cat /storage-test/second.txt`, `sync`, reboot, and read the second file again. The old `/apps/mld-demo.elf` should still be executable if it was saved before migration.

Host import/export requires QEMU stopped. `python3 tools/microfs.py export disk.img /projects/hello.py hello-backup.py` exports exact bytes; the destination must not exist. `python3 tools/microfs.py import disk.img hello-backup.py /projects/restored.py --text` imports ASCII text (normalizes CRLF). Without `--text`, import treats bytes as binary. Import overwrites an existing destination file of the same name; choose a fresh name if needed.

## Design and format

4096 nodes (root included), fixed 44-byte metadata records, 4 MiB arena with 256-byte allocation granularity including a NUL sentinel. Files use only rounded required space. Empty files consume 256 bytes; directories consume metadata only. Extents are contiguous in the arena; resize shifts later extents and updates offsets. No persistent pointers. Removing a file releases both its node and allocation. Metadata and allocated arena bytes are written in each checkpoint, not all 4 MiB when mostly empty. Capacity of user data is lower than 4 MiB due to padding. The maximum individual file remains 16383 bytes; the native ELF limit and IPC buffers are unchanged. This design is RAM-backed, compaction is O(arena size + nodes), and `sync` is a full snapshot of live data, not an incremental disk-block journal. No changes to compiler, library or protection domain count.

Disk format v4: 512-byte sectors, base sector 8192, each slot reserves 1 header sector plus ceil((180232 + 4194304)/512) payload sectors. Header is five little-endian u32 values (magic, version, generation, payload size, CRC32). Payload comprises 4096 metadata records `<BBBx i I 24s II`, a signed cwd, an unsigned arena length, and the allocated arena prefix. New 32 MiB images reserve space for both slots. Existing v1/v2/v3 checkpoint areas are retained during migration. Alternate slots, payload first and CRC header last. A valid older snapshot is used if the newest fails validation; there is no power-loss guarantee beyond the existing driver/backend ordering. Always keep backups. The host disk guard refuses legacy disks, corrupted known-format disks with no valid v4 checkpoint, and unrecognized nonblank disks. The user must not bypass the guard or use the offline utility while QEMU is running.

## Verification

`make test-integration` exercises real filesystem and shell sources with simulated notifications and disk, including a full 4096-node stress test, arena exhaustion, compaction, reuse, large checkpoint reboot, CRC fallback and legacy migration. The Python tests migrate a full 48-entry v3 image and check that all files survive, the original is byte-identical, an extra file can be imported, exported bytes match, and overlapping extents are rejected. These are host tests, not actual QEMU execution. Production Microkit SDK and QEMU are not available in the build environment. The actual guest boot and real VirtIO behavior require verification. C17 conformance and mature compiler/library ports remain unfinished (see `docs/c17-coverage.md`).
