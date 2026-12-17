# IA-64 in lld

lld links static IA-64 Linux executables (`-m elf64_ia64`). The code is
in `lld/ELF/Arch/IA64.cpp`. The output is equivalent to the output of
GNU `ld`. Shared objects, PIE and dynamic linking are not supported yet.

## Use

```sh
clang --target=ia64-unknown-linux-gnu --sysroot=$SYSROOT -static -O2 \
  -fuse-ld=lld prog.c -o prog
```

## Memory layout

| Item | Value |
|------|-------|
| Image base (text segment) | `0x4000000000000000` (region 2) |
| Data segments | Region 3: lld adds `0x2000000000000000` to the address of the first writable segment |
| Maximum page size | 64 KiB |
| Common page size | 16 KiB |
| `gp` (`__gp`) | The start of the generic GOT, in `.got` |

lld puts the read-only data and the code in one segment for IA-64
(`--no-rosegment` is the default). The unwind table gives code addresses
relative to the start of the segment of the table (`@segrel`). The
unwinders use the segment of the code. When the two are in one segment,
the two bases are the same. `--rosegment` makes separate segments.

## Bundles and instruction relocations

The code is a sequence of 16-byte bundles. A bundle has a 5-bit template
and three 41-bit slots. The offset of an instruction relocation is the
bundle address plus the slot number (0, 1 or 2). lld finds the slot from
the low 4 bits of the offset and changes the fields of that slot. The
encoders are in `llvm/include/llvm/BinaryFormat/IA64.h`. The integrated
assembler uses the same encoders.

The relocations of `movl` and `brl` (`IMM64`, `PCREL60B` and the other
`64I` relocations) are at slot 1. The value goes in slot 1 (the L part)
and slot 2 (the X part).

A branch displacement counts from the bundle, in units of 16 bytes. A
branch to an undefined weak function goes to its own bundle.

## Linkage table (`@ltoff`)

An `@ltoff(sym + addend)` relocation gives the `gp`-relative offset of a
linkage table entry. The entry has the value `sym + addend`. The generic
GOT of lld has one entry for each symbol, and it adds the addend to the
address of the entry. Thus lld does not use the generic GOT for `@ltoff`.

The section `LtoffSection` has one 8-byte entry for each pair of a symbol
and an addend. It has the name `.got`, so its entries go in the output
section `.got`, near `gp`. The compiler refers to constants in mergeable
sections (`.rodata.cst*`) with a section symbol and an addend. lld finds
the merged address of each entry.

The generic GOT keeps the TLS entries (`@ltoff(@tprel)`,
`@ltoff(@dtpmod)` and `@ltoff(@dtprel)`).

## Function descriptors (`@fptr`)

A function pointer is the address of an official function descriptor.
A descriptor has the entry address of the function and the `gp` value.
lld makes one 16-byte descriptor in `.opd` for each function that an
`@fptr` relocation names. `@ltoff(@fptr(fn))` gets a linkage table entry
with the address of the descriptor.

The pointer of an undefined weak function is 0.

Before the parallel relocation scan, lld reads the relocations of all
sections one time. It makes the descriptors and the linkage table entries
in the order of the relocations. Thus the output is the same for each
number of threads.

## Unwind tables

The unwind table sections of all the text sections go in one
`.IA_64.unwind` output section. `SHF_LINK_ORDER` puts the entries in the
order of the code. The `.IA_64.unwind_info` sections go in one
`.IA_64.unwind_info` output section. `PT_IA_64_UNWIND` covers
`.IA_64.unwind`.

`@segrel` (`SEGREL32LSB`, `SEGREL64LSB`) is the value minus the start of
the segment of the section that has the relocation. A value below the
start gives 0, as with GNU `ld`. `@secrel` is the value minus the start of
the output section of the symbol.

## TLS

IA-64 uses TLS variant 1. The thread pointer (`r13`) points to a 16-byte
TCB, and the TLS block follows it.

| Model | Relocations | lld |
|-------|-------------|-----|
| Local Exec | `TPREL14`, `TPREL22`, `TPREL64I` | Offset from the thread pointer |
| Initial Exec | `LTOFF_TPREL22` | A GOT entry with the offset |
| General Dynamic | `LTOFF_DTPMOD22`, `LTOFF_DTPREL22` | A pair of GOT entries (module 1, offset) |

lld does not change the code of one TLS model to another model.

## Limits

- Static executables only: no shared objects, PIE, PLT or dynamic
  relocations.
- No relaxation. `LTOFF22X` is linked as `LTOFF22`, and lld ignores
  `LDXMOV`. GNU `ld` changes some linkage table loads to moves.
- A branch must reach its target in 16 MiB (`PCREL21B`). lld makes no
  long-branch stubs.
- Only the little-endian relocations (`LSB`).

## Tests

The tests are `lld/test/ELF/ia64-*.s`. The `clang-retro IA-64 tests`
workflow runs them. The tests check the bundles in hexadecimal. The
comments in the tests give the values in the fields.

```sh
ninja -C build lld llvm-mc llvm-readelf llvm-objdump FileCheck not
build/bin/llvm-lit lld/test/ELF/ia64-*.s
```

The Linux tests of `clang-retro/unix-sdk` run in Ski when they are linked
with lld (`-fuse-ld=lld`).
