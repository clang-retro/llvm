# DEC Alpha in lld

`lld-link` links Windows NT executables and DLLs for DEC Alpha
(`-machine:alpha`). The output is a PE32 image with the machine type
`IMAGE_FILE_MACHINE_ALPHA` (0x184). The MinGW front end
(`ld.lld -m alphape`) gives the same result.

## Use

```sh
llvm-mc -triple=alpha-pc-windows-gnu -filetype=obj prog.s -o prog.obj
llvm-lib -machine:alpha -def:kernel32.def -out:kernel32.lib
lld-link -machine:alpha -subsystem:console,4.0 -entry:start \
  prog.obj kernel32.lib -out:prog.exe
```

The default image base is 0x400000 for an executable and 0x10000000 for a
DLL. The default section alignment is 8 KB (`SectionAlignment` 0x2000),
the page size of the Alpha. Use `-align` to set a different alignment.

## Relocations

| Relocation | Result |
| --- | --- |
| `IMAGE_REL_ALPHA_REFHI` | The high 16 bits of the address. lld adds 0x8000 first, because the low half is signed. The next `IMAGE_REL_ALPHA_PAIR` entry gives the low 16 bits of the addend. |
| `IMAGE_REL_ALPHA_REFLO` | The low 16 bits of the address. |
| `IMAGE_REL_ALPHA_BRADDR` | The word displacement from the next instruction, in the 21-bit branch field. lld adds the value in the field. A target that is more than 4 MiB away is an error. |
| `IMAGE_REL_ALPHA_REFLONG` | The 32-bit address. |
| `IMAGE_REL_ALPHA_REFQUAD` | The 32-bit address, sign-extended to 64 bits. |
| `IMAGE_REL_ALPHA_REFLONGNB` | The 32-bit RVA. |
| `IMAGE_REL_ALPHA_SECREL` | The offset in the output section. |
| `IMAGE_REL_ALPHA_SECTION` | The output section index. |
| `IMAGE_REL_ALPHA_HINT`, `IMAGE_REL_ALPHA_ABSOLUTE` | No change. The hint is only a prediction for the processor. |

The code generator does not use `gp`. Thus lld does not support the
relocations that use `gp` (`GPREL32`, `LITERAL`, `LITUSE`, `GPDISP`,
`GPRELHI` and `GPRELLO`), or `INLINE_REFLONG`, `MATCH` and the `REFQ`
relocations. lld shows an error for these relocations.

The REFHI and PAIR code is shared with MIPS. When lld reads an object,
it moves the PAIR values to a table and gives each PAIR entry the symbol
of its REFHI entry. Thus garbage collection, ICF and the PDB writer see
only real symbol indexes.

## Base relocations

| Relocation | Base relocation |
| --- | --- |
| `REFLONG` | `IMAGE_REL_BASED_HIGHLOW` |
| `REFQUAD` | `IMAGE_REL_BASED_HIGHLOW` on the low 32 bits |
| `REFHI` | `IMAGE_REL_BASED_HIGHADJ`, with a second slot for the low 16 bits of the address |

The image is always in the low 2 GiB of the address space. Thus the high
32 bits of a `REFQUAD` field do not change when the loader moves the
image. The loader moves an image in steps of 64 KiB, so `REFLO` does not
need a base relocation.

## Import thunks

A call to a DLL function goes to an import thunk. The thunk loads the
address from the import address table and jumps to it:

```asm
        ldah    t12, %hi(__imp_func)(zero)
        ldl     t12, %lo(__imp_func)(t12)
        jmp     zero, (t12)
```

The function gets its own address in `t12`, as the Windows NT calling
convention requires. The thunk has a `HIGHADJ` base relocation. The thunk
code is shared with MIPS (`ImportThunkChunkHiLo` in
`lld/COFF/Chunks.h`).

## Function tables

A `.pdata` entry for Alpha has five 32-bit words: the start address, the
end address, the exception handler, the handler data and the end of the
prologue. The words are virtual addresses. lld sorts the entries by start
address, as for MIPS and PowerPC. The sort does not move the base
relocations. Thus all entries must have relocations on the same fields.
lld shows a warning when this is not true.

## Tests

`lld/test/COFF/alpha-relocs.s` and `lld/test/COFF/alpha-pdata.s`. The
`clang-retro Alpha tests` workflow runs them.
