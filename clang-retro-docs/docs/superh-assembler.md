# SuperH assembler

This page tells about the SuperH integrated assembler and disassembler. For
an overview, refer to [SuperH](superh.md).

## Instructions

The instruction tables (`SuperHInstrInfo.td`) have all the SH-1, SH-2,
SH-2E, SH-3, SH-3E, SH-4 and SH-4A instructions. Each instruction has the
CPUs that have it. The assembler and the disassembler accept an instruction
only for these CPUs, as GNU `as` and `objdump -m` do.

The SH-DSP instructions are not in the tables.

The syntax is the GNU syntax:

- Comments start with `!`.
- `.align` and `.p2align` give a power of two.
- A PC-relative operand is a label or `.+N`, for example `bra .L1` or
  `mov.l .LC0,r1`.
- `fmov` with `dr` and `xd` registers needs `FPSCR.SZ` = 1 at run time.
  The assembler accepts these forms for the SH-4 and SH-4A.

## Checks against GNU binutils

The checks use all 65,536 16-bit encodings for each CPU (`sh1`, `sh2`,
`sh2e`, `sh3`, `sh3e`, `sh4`, `sh4-nofpu`, `sh4a`, `sh4a-nofpu`):

1. GNU `objdump` and `llvm-objdump` disassemble all the encodings. The
   text must be the same, and the two tools must agree on which encodings
   are not valid.
2. `llvm-mc` assembles the GNU text again. The bytes must be the same as
   the original encodings.

| CPU | Valid encodings | Differences |
| --- | --- | --- |
| `sh1` | 52,168 | 0 |
| `sh2` | 53,752 | 0 |
| `sh2e` | 57,592 | 0 |
| `sh3` | 54,923 | 0 |
| `sh3e` | 58,779 | 0 |
| `sh4` | 59,033 | 0 |
| `sh4-nofpu` | 55,115 | 0 |
| `sh4a` | 59,131 | 0 |
| `sh4a-nofpu` | 55,212 | 0 |

The tests `llvm/test/MC/SuperH/sh4a-insns.s` and
`llvm/test/MC/Disassembler/SuperH/sh4a.txt` keep one example of each
instruction form, with the GNU bytes.

## Relocations

| Relocation | Use |
| --- | --- |
| `R_SH_DIR32` | `.long sym` |
| `R_SH_REL32` | `.long sym-.` |
| `R_SH_GOT32`, `R_SH_GOTOFF`, `R_SH_PLT32`, `R_SH_GOTPC` | `@GOT`, `@GOTOFF`, `@PLT`, `_GLOBAL_OFFSET_TABLE_` |
| `R_SH_TLS_GD_32`, `R_SH_TLS_LD_32`, `R_SH_TLS_LDO_32`, `R_SH_TLS_IE_32`, `R_SH_TLS_LE_32` | `@TLSGD`, `@TLSLDM`, `@DTPOFF`, `@GOTTPOFF`, `@TPOFF` |
| `R_SH_DIR8WPN`, `R_SH_IND12W`, `R_SH_DIR8WPL`, `R_SH_DIR8WPZ` | A branch or a PC-relative load to a symbol in another section. |

The assembler writes the addend of the 32-bit relocations in the relocated
field and sets `r_addend` to 0, as GNU `as` does. GNU `ld` uses only the
value in the field.

The ELF header flags (`e_flags`) give the CPU, with the GNU values
(`EF_SH1` to `EF_SH4A`).
