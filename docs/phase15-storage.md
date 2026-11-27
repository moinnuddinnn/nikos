# v1.5 storage design

| Format | Base sector | Slot stride | Node size | Snapshot bytes |
|---|---:|---:|---:|---:|
| v1 | 0 | 33 | 292 | 14020 |
| v2 | 128 | 389 | 4132 | 198340 |
| v3 | 1024 | 1541 | 16420 | 788164 |

Sector size: 512. v3 uses slot header sectors 1024 and 2565, payloads 1025..2564 and 2566..4105. The v1/v2 regions are untouched by v3. File metadata uses the existing little-endian node format with 48 entries, 24-byte names, root node zero and 16,384 bytes of storage per entry. A file's byte count does not include the final sentinel zero. The entire state remains in filesystem PD RAM; the disk is a snapshot, not an allocated block filesystem. `sync` writes an inactive slot's 1540 sectors then commits its header. CRC and state validation allow fallback to the older v3 slot if the latest snapshot is corrupted. This is not a production crash-consistency guarantee, nor a journaled filesystem.

The existing filesystem IPC remains a single-client request/response sequence protocol. Shared region size is 0x5000 with 4 KiB pages. The larger editor payload is 16,384 bytes. Its text is checked by the filesystem before mutation. The shell and filesystem addresses remain at 0x04030000 in their respective PDs and do not overlap the next mapping at 0x04040000.

The new ephemeral descriptor table belongs to the filesystem service and is not stored in checkpoint data. Read and write operations are serialized with other shell requests. Read results also expose bytes in the shared edit_text field and their count in edit_length; clients should inspect the operation reply before reading them. The present command protocol is not a stable multi-client ABI. No dynamic process creation or new authority is granted to the native runner.
