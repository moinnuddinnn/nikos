# Micro-OS v1.9.7 — MCC arrays, functions and native linking

This is an incremental compiler release on top of the guest-tested v1.9.6. The disk format (MicroFS v3), Microkit XML, twelve protection domains, MicroPython version and host SDK ABI are unchanged. Existing compiled ELF files remain usable. This is not full ISO C17, TinyCC, Picolibc or a general linker.

## Upgrade and build

In v1.9.6: `sync`, then stop QEMU (Ctrl+A then X). Extract the new ZIP beside the working installation and run from `micro-os-phase197`:

```sh
cp -n ../micro-os-phase196/disk.img disk.img
mkdir -p third_party
cp -a ../micro-os-phase196/third_party/micropython third_party/
make python-fetch
make check
make test-mcc-advanced
make test
make test-compiler
make clean
make python-build
make
make run
```

Copy the disk only on first upgrade. Never run two guests against the same writable disk. No host import is needed for the examples below. The compiler template is already included. To rebuild the template, run `make mcc-template` (requires Clang/LLD), then `make test-mcc-linked test-mcc-advanced` and rebuild the OS. If the 48-entry MicroFS limit is reached, back up your disk before removing unwanted files. `fsinfo` reports filesystem use. The editor remains ASCII; use RAW mode (Ctrl+T) if pasting code causes indentation issues.

## Guest test 1: arrays + helper functions + real libc call

Open `edit /projects/arrays.c` (create `/projects` first if absent). Type or paste `examples/mcc_arrays.c`. Ctrl+R saves, compiles, creates `/projects/arrays.elf` and executes it. Expected output after the compilation message:

```
9
4
49
1
16
79
5
[SDK] exit status 0
```

The result is the sum of squared array values (79) and the absolute difference of the first two squared elements (5). The helper `distance` calls the actual linked `abs` library function. The same program can be built with `cc /projects/arrays.c -o /projects/arrays.elf` and run with `runfile /projects/arrays.elf`. The resulting two-segment ELF is 8212 bytes with the included template. Run `sync`, exit and reboot to verify persistence, then execute the saved ELF again.

## Guest test 2: invalid index and recovery

Open `edit /projects/bounds.c` and enter:

```c
#include <stdio.h>
int main(void) {
    int a[3] = {10, 20, 30};
    int i = 3;
    printf("%d\n", a[i]);
    return 0;
}
```

Ctrl+R should report `[C] runtime limit, array bounds or division by zero` and `[C] exit status 1`. The same applies to a negative index. This is a checked failure, not an intentional kernel fault, and the runner should remain usable. Verify with `runfile /projects/arrays.elf`. This experiment only checks MCC-generated code, not arbitrary imported native binaries.

## Supported language additions

- Fixed-length local `int` arrays of 1–32 elements, with optional brace initializers, zero fill of omitted elements and deterministic zero initialization of uninitialized arrays (a subset-specific behavior, not standard C semantics).
- Indexed reads and assignments, including expressions as indices. Bounds are checked before loads and stores. No array decay, pointers, multidimensional arrays or array parameters.
- Up to eight helper definitions before `main`, returning `int` and accepting zero, one or two `int` parameters. Previously defined helpers may be called; recursion and forward references are rejected. Calls can appear in expressions or as statements. No external user functions, prototypes, variadic functions, globals or function pointers.
- ASCII character constants, including `\n`, `\r`, `\t`, `\0`, quote and backslash escapes.
- Logical `!`, `&&`, `||` with short-circuit evaluation, returning 0 or 1. Standard relative precedence with equality, relational and arithmetic operators.
- 128 integer storage slots total across all lexical declarations, max 32 simultaneously visible names. No local name shadowing of helpers. Generated code remains limited to 1920 bytes, loop budget to 4095 entered iterations across the program, and output to 127 records. Larger programs may fail compilation. These are deliberately tight limits.
- Existing standard-library dispatch (`abs`, `rand`, `srand`, selected ctype, `time(NULL)`, `mos_argument`) remains accessible inside helpers. The complete linked library surface has not been exposed to MCC. Host SDK remains more capable.

## Implementation

MCC generates native AArch64 `BL`/`RET`, saving each helper's incoming link register on a 16-byte stack slot. Internal calls use the compiler's private convention: first integer argument in w0, optional second in w10; x1 points to scratch and x2 to the SDK dispatch callback. This is not the public AAPCS64 interface; the existing outer SDK wrapper and external callback preserve the necessary ABI state. Helper frames are nonrecursive, with disjoint compiler-assigned local slots in scratch words 512–639. The SDK template's scratch array has grown from 544 to 640 words. A common failure epilogue restores the main frame before returning status 1. Array indexing uses an unsigned bound comparison and scaled register-offset AArch64 load/store. Logical operations branch over unnecessary RHS evaluation.

The linked template remains a two-segment fixed-address executable; no object files, relocations, or archive linker are implemented. The existing library template is compiled at OS build/development time; actual user source is compiled in the guest. No production source has a dependency on the host Python instruction model.

## Verification and limits

`make test-mcc-advanced` compiles the new example using actual MCC and validates the emitted ELF using the production validator. It models instructions, branches, register preservation, stack state, array bounds, nested helper calls, and logical operators. Library dispatch is modeled in that test; `make test-mcc-linked` separately executes the actual MicroLibC adapter on the host. The modified filesystem/terminal test compiles an array/helper program with simulated IPC, commits and reloads the generated executable. All 17 OS C files were cross-compiled with Clang and substitute Microkit headers. The environment has no actual Microkit SDK, GCC AArch64 cross toolchain or QEMU; real ARM execution and full guest integration must be verified on the user's machine.

## Remaining road to v2.0

The expanded compiler is still an integer C subset. The major outstanding work is a real general compiler/linker (TinyCC is a research candidate), upstream libc/libm integration (Picolibc remains an experimental optional math build), full stdio including input, full mathematical and wide-character I/O, long-double and type-generic support, and C17 conformance tests. No version number alone establishes compliance. The target for v2.0 remains library integration and verification, before graphics. Optional C17 threading support must be implemented or accurately documented as unavailable. The trusted runner is not a sandbox for hostile machine code.
