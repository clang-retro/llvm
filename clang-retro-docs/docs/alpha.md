# DEC Alpha

The fork has a new back end for the DEC Alpha architecture
(`llvm/lib/Target/Alpha`). The target is for Windows NT 3.1 to 4.0 on
Alpha. The back end is experimental: build it with
`-DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=Alpha`.

Upstream LLVM removed its old Alpha back end in 2011. This back end is
new code. The old back end is a reference only.

## Status

The work is in steps. Each step is a separate pull request.

| Step | Contents | Status |
| --- | --- | --- |
| A1 | Target registration, triple, data layout, COFF tools | Done |
| A2 | MC layer: registers, instructions, assembler, disassembler, COFF writer | Not started |
| A3 | Code generation for the Windows NT calling convention | Not started |
| A4 | Clang driver (`alpha-pc-windows`) and lld | Not started |
| A5 | `.pdata` function tables, sysroot and packaging | Not started |

## Triple

| Triple | Object format | Data layout |
| --- | --- | --- |
| `alpha-pc-windows4.0-gnu` | COFF | `e-m:w-p:32:32-i64:64-n64-S128` |
| `alpha-unknown-linux-gnu` | ELF | `e-m:e-p:64:64-i64:64-n64-S128` |

The architecture names `alphaev4`, `alphaev5`, `alphaev56` and `alphaev6`
also give `alpha`.

Windows NT on Alpha uses 64-bit registers and 32-bit pointers. A pointer
in a register is a sign-extended 32-bit value.

## COFF objects

The machine type is `IMAGE_FILE_MACHINE_ALPHA` (0x184).
`IMAGE_FILE_MACHINE_ALPHA64` (0x284) is known to the tools, but the
toolchain does not make it.

`llvm-readobj`, `llvm-objdump`, `obj2yaml` and `yaml2obj` know the Alpha
relocation types `IMAGE_REL_ALPHA_ABSOLUTE` (0x0) to
`IMAGE_REL_ALPHA_GPRELHI` (0x17).

Some relocations do not refer to a symbol. For these, the
`SymbolTableIndex` field holds a value:

| Relocation | Value in `SymbolTableIndex` |
| --- | --- |
| `IMAGE_REL_ALPHA_PAIR` | The low 16 bits of the address, as a signed number. It follows `IMAGE_REL_ALPHA_REFHI`. |
| `IMAGE_REL_ALPHA_MATCH` | The distance in bytes to the matching instruction. It follows `IMAGE_REL_ALPHA_INLINE_REFLONG`. |
| `IMAGE_REL_ALPHA_LITUSE` | The type of use of a literal. |
| `IMAGE_REL_ALPHA_GPDISP` | The distance in bytes to the matching `lda` instruction. |

The tools show the value in place of a symbol name. The shared helpers
`COFF::relocationHasValue` and `COFF::getRelocationValue` in
`llvm/BinaryFormat/COFF.h` find these relocations for MIPS, PowerPC and
Alpha.

## Import libraries

`llvm-dlltool -m alpha` and `llvm-lib /machine:alpha` make Alpha import
libraries. The import descriptors use `IMAGE_REL_ALPHA_REFLONGNB`.
