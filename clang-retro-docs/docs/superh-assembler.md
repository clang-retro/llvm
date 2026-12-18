# SuperH assembler

This page tells about the SuperH integrated assembler and disassembler. For
an overview, refer to [SuperH](superh.md).

## Instructions

The instruction tables (`SuperHInstrInfo.td`, `SuperHInstrFPU.td` and
`SuperHInstrSH2A.td`) have all the SH-1, SH-2, SH-2E, SH-3, SH-3E, SH-4,
SH-4A and SH-2A instructions. Each instruction has the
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

## SH-2A instructions

The SH-2A has 16-bit and 32-bit instructions. A 32-bit instruction is two
16-bit words. The high word comes first. In little-endian mode, each word
is little endian. The disassembler decodes a word as a 16-bit instruction
first. If the word is not a 16-bit instruction, it decodes the word and the
next word as a 32-bit instruction.

The SH-2A also has the dynamic shifts of the SH-3 (`shad`, `shld`, `pref`)
and the SH-4 double-precision FPU instructions. It does not have `fipr`,
`ftrv`, `fsca`, `fsrra` and `frchg`, or the SH-3 system instructions.

The single and the pair forms of the 32-bit `fmov` have the same encoding.
`FPSCR.SZ` selects the form at run time. As GNU `objdump` does, the
disassembler shows `fmov.d` (displacement times 8) for an even register
number and `fmov.s` (displacement times 4) for an odd register number.

## Checks against GNU binutils

The script `llvm/utils/clang-retro/superh-isa/compare-gnu.py` does the
checks. It uses all 65,536 16-bit words for each CPU (`sh1`, `sh2`, `sh2e`,
`sh2a`, `sh2a-nofpu`, `sh3`, `sh3e`, `sh4`, `sh4-nofpu`, `sh4a`,
`sh4a-nofpu`), in big-endian and in little-endian mode. A `nop` word comes
after each word, so that a 32-bit instruction has a second word. For the
SH-2A, it also uses 12 first words of 32-bit instructions, each with all
65,536 second words.

1. GNU `objdump` and `llvm-objdump` disassemble all the words. The text
   at each address must be the same, and the two tools must agree on which
   words are not valid.
2. GNU `as` and `llvm-mc` assemble the GNU text again. The bytes must be
   the same. (A text can have two encodings, for example a 32-bit move with
   a small displacement. Both assemblers select the 16-bit form.)

| CPU | Valid encodings | Differences |
| --- | --- | --- |
| `sh1` | 52,168 | 0 |
| `sh2` | 53,752 | 0 |
| `sh2e` | 57,592 | 0 |
| `sh2a` | 59,308 16-bit, 896 32-bit first words | 0 |
| `sh2a-nofpu` | 55,435 16-bit, 896 32-bit first words | 0 |
| `sh3` | 54,923 | 0 |
| `sh3e` | 58,779 | 0 |
| `sh4` | 59,033 | 0 |
| `sh4-nofpu` | 55,115 | 0 |
| `sh4a` | 59,131 | 0 |
| `sh4a-nofpu` | 55,212 | 0 |

The 32-bit test (12 first words with all 65,536 second words) compares
1,561,107 instructions for `sh2a` and 1,528,971 for `sh2a-nofpu`, with 0
differences.

The tests `llvm/test/MC/SuperH/sh4a-insns.s`,
`llvm/test/MC/SuperH/sh2a-insns.s`,
`llvm/test/MC/Disassembler/SuperH/sh4a.txt` and
`llvm/test/MC/Disassembler/SuperH/sh2a.txt` keep examples of each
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
(`EF_SH1` to `EF_SH4A`, `EF_SH2A` and `EF_SH2A_NOFPU`).
