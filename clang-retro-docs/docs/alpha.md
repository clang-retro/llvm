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
| A2 | MC layer: registers, instructions, assembler, disassembler, COFF writer | Done |
| A3 | Code generation: integer code and the Windows NT calling convention | Done |
| A3b | Code generation: floating-point compares and conversions, variable arguments | Done |
| A4a | lld: relocations, import thunks and `.pdata` sort | Done |
| A4b | Clang target, `va_arg` and driver (`alpha-pc-windows`) | Done |
| A5a | `.pdata` function tables and an unwinder-compatible prologue | Done |
| A5b | Redistributable sysroot (win32-sdk `win-alpha`) and packaging | In progress |
| A6 | Local test on the es40 emulator (win32-sdk `tools/es40-test.py`) | In progress |
| A7 | Scheduling models (EV4, EV5, EV6) | Done |

The code generator has its own page: [DEC Alpha code generator](alpha-codegen.md).
The linker has its own page: [DEC Alpha in lld](alpha-lld.md).
Clang has its own page: [DEC Alpha in clang](alpha-clang.md).

## Triple

| Triple | Object format | Data layout |
| --- | --- | --- |
| `alpha-pc-windows4.0-gnu` | COFF | `e-m:w-p:32:32-i64:64-n64-S128` |
| `alpha-unknown-linux-gnu` | ELF | `e-m:e-p:64:64-i64:64-n64-S128` |

The architecture names `alphaev4`, `alphaev5`, `alphaev56` and `alphaev6`
also give `alpha`.

Windows NT on Alpha uses 64-bit registers and 32-bit pointers. A pointer
in a register is a sign-extended 32-bit value.

## Assembler and disassembler

`llvm-mc` assembles Alpha code to COFF objects, and `llvm-objdump -d`
disassembles it:

```sh
llvm-mc -triple=alpha-pc-windows-gnu -filetype=obj prog.s -o prog.obj
llvm-objdump -d -r prog.obj
```

The syntax is the syntax of the GNU assembler:

```asm
        lda     sp, -16(sp)
        stq     ra, 0(sp)
        ldah    t0, %hi(table)(zero)
        ldl     a0, %lo(table)(t0)
        jsr     ra, (t12), func
        addt/su f0, f1, f2
```

- Registers: the software names (`v0`, `t0` to `t12`, `s0` to `s5`, `fp`,
  `a0` to `a5`, `ra`, `at`, `gp`, `sp`, `zero`), `pv` and `s6`, or `$N`,
  `rN`, `$fN` and `fN`. The disassembler writes the software names.
- An address in a memory instruction must use `%hi(sym)` (for `ldah`) or
  `%lo(sym)` (for `lda`, loads and stores). `%hi` adds 0x8000 before it
  takes the high 16 bits, because the low 16 bits are signed.
- A qualifier follows the mnemonic after a slash: `/c`, `/m`, `/d`, `/u`,
  `/su`, `/sui` and their combinations, `/v`, `/sv`, `/svi`.
- Aliases: `nop`, `unop`, `fnop`, `clr`, `mov`, `not`, `negl`, `negq`,
  `sextl`, `fmov`, `fneg`, `fabs`, `fclr`, `br label`, `ret`,
  `jsr ra, (rb)`, `jmp (rb)`, `mf_fpcr fa`, `mt_fpcr fa`.
- PALcode calls: `call_pal N`, and the Windows NT names `halt`, `bpt`,
  `callsys`, `imb`, `gentrap` and `rdteb`.

The base instruction set is always available. Select a CPU, or give the
extensions with `-mattr=`:

| CPU | Extensions |
| --- | --- |
| `generic`, `ev4`, `ev45`, `ev5` | none |
| `ev56` | `bwx` |
| `pca56` | `bwx`, `max` |
| `ev6` | `bwx`, `fix`, `max` |
| `ev67` | `bwx`, `cix`, `fix`, `max` |

Only the IEEE floating-point instructions are available. Windows NT does
not use the VAX formats.

The Alpha target writes only COFF objects. Use a Windows triple to make an
object file.

## Fixups and relocations

| Source | Relocation |
| --- | --- |
| `%hi(sym)` | `IMAGE_REL_ALPHA_REFHI`, then `IMAGE_REL_ALPHA_PAIR` with the low 16 bits of the addend |
| `%lo(sym)` | `IMAGE_REL_ALPHA_REFLO` |
| `br`, `bsr` or a conditional branch to another section or an external symbol | `IMAGE_REL_ALPHA_BRADDR` |
| The hint of `jmp`, `jsr` or `ret` | `IMAGE_REL_ALPHA_HINT` |
| `.long sym` | `IMAGE_REL_ALPHA_REFLONG` |
| `.quad sym` | `IMAGE_REL_ALPHA_REFQUAD` |
| `.rva sym` | `IMAGE_REL_ALPHA_REFLONGNB` |
| `.secrel32 sym` | `IMAGE_REL_ALPHA_SECREL` |
| `.secidx sym` | `IMAGE_REL_ALPHA_SECTION` |

A branch to a label in the same section has no relocation. The assembler
writes the displacement.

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
