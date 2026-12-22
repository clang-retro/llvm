# SuperH assembler

This page tells about the SuperH integrated assembler and disassembler. For
an overview, refer to [SuperH](superh.md).

## Instructions

The instruction tables (`SuperHInstrInfo.td`, `SuperHInstrFPU.td`,
`SuperHInstrSH2A.td` and `SuperHInstrDSP.td`) have all the SH-1, SH-2,
SH-2E, SH-3, SH-3E, SH-4, SH-4A, SH-2A and SH-DSP instructions. Each
instruction has the
CPUs that have it. The assembler and the disassembler accept an instruction
only for these CPUs, as GNU `as` and `objdump -m` do.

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

## SH-DSP instructions

The CPUs `sh-dsp` (SH-2 with the DSP), `sh3-dsp` (SH-3 with the DSP) and
`sh4al-dsp` (SH-4A with no FPU, with the DSP) have the DSP unit. The DSP
instructions use the FPU opcodes. Thus, a CPU with the DSP has no FPU.

The DSP has these instructions:

- The DSP registers: `a0`, `a1`, `a0g`, `a1g`, `m0`, `m1`, `x0`, `x1`,
  `y0`, `y1`. The control registers `dsr`, `mod`, `rs` and `re`. The
  assembler accepts these names only for a CPU with the DSP.
- `lds`, `sts`, `ldc` and `stc` with the DSP registers.
- The repeat control: `setrc`, `ldrs` and `ldre`. The `sh4al-dsp` also
  has `ldrc`.
- `movs.w` and `movs.l` (single data transfer, 16 bits).
- `movx` and `movy` (double data transfer, 16 bits). A `movx` and a
  `movy` go on one line. `nopx` and `nopy` fill an empty part.
- The parallel instructions (32 bits), for example `padd`, `psub`,
  `pmuls`, `psha` and `pcopy`. A line can have a `pmuls` and an ALU
  operation, and a `movx` and a `movy`. A `dct` or `dcf` prefix makes the
  operation conditional on the DC flag.
- The `sh4al-dsp` only: `clrdmxy`, `setdmx`, `setdmy`, `pclr` with
  `pmuls`, and a `movx` or `movy` that uses the other address registers.

The codec (`MCTargetDesc/SuperHDSPCodec.cpp`) encodes and decodes the
double data transfers and the parallel instructions. The instruction tables
have one generic instruction for each of the two forms.

The assembler does not accept the GNU `repeat` macro. That macro needs the
`R_SH_LOOP_START` and `R_SH_LOOP_END` relocations. GNU `ld` 2.42 stops on
these relocations. Use `ldrs`, `ldre` and `setrc`.

GNU `objdump` 2.42 has an error: a double data transfer word with a
direction bit and no address mode shows a wrong name. These 96 words are
not valid. The assembler and the disassembler do not accept them, and the
compare script does not use them.

## J2 instructions

The CPU `j2` (J-core J2) has the SH-2 instructions, `shad` and `shld`, and
`cas.l`. It does not have `pref` or the SH-3 system instructions.

`cas.l rm,rn,@r0` is a compare-and-swap. If the 32-bit word at `@r0` is
equal to `rm`, the instruction writes `rn` to the word and sets T to 1.
Else it sets T to 0. In both cases, `rn` gets the old value of the word.
The encoding is `0010nnnnmmmm0011`. The ELF flag is `EF_SHJ2` (14), as in
the J2 patch of binutils. GNU `ld` 2.42 without that patch does not accept
an object with this flag. Link J2 objects with a binutils that has the J2
patch (for example the binutils of musl-cross-make).

GNU binutils 2.42 does not have the J2. The J2 support of J-core is a patch
of binutils. For the check, a local GNU binutils 2.42 build gets the
`cas.l` entry of that patch, in the `sh2a-nofpu-or-sh3-nommu` set. That set
also has `pref`. The compare script then finds 16 differences, which are
the 16 `pref` words. All the other words agree, in big-endian and in
little-endian mode. CI does not do this check, because the CI binutils does
not have `cas.l`. The tests `llvm/test/MC/SuperH/j2-insns.s` and
`llvm/test/MC/Disassembler/SuperH/j2.txt` keep the bytes.

## Checks against GNU binutils

The script `llvm/utils/clang-retro/superh-isa/compare-gnu.py` does the
checks. It uses all 65,536 16-bit words for each CPU (`sh1`, `sh2`, `sh2e`,
`sh2a`, `sh2a-nofpu`, `sh3`, `sh3e`, `sh4`, `sh4-nofpu`, `sh4a`,
`sh4a-nofpu`, `sh-dsp`, `sh3-dsp`, `sh4al-dsp`), in big-endian and in
little-endian mode. A `nop` word comes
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
| `sh-dsp` | 55,978 | 0 |
| `sh3-dsp` | 57,149 | 0 |
| `sh4al-dsp` | 58,385 | 0 |
| `j2` | 54,520 | 16 (`pref`, refer to [J2 instructions](#j2-instructions)) |

The 32-bit test (12 first words with all 65,536 second words) compares
1,561,107 instructions for `sh2a` and 1,528,971 for `sh2a-nofpu`, with 0
differences.

The DSP test (`dsp32` mode) uses 8 first words of parallel instructions,
each with all 65,536 second words. It also uses all the first words from
`0xf800` to `0xfbff`, each with 5 second words. It compares 70,421
instructions for `sh-dsp` and `sh3-dsp`, and 163,621 for `sh4al-dsp`, with
0 differences. For `sh-dsp` and `sh3-dsp`, GNU `objdump` shows 3,120
`sh4al-dsp` instructions. Both assemblers refuse them for these CPUs.

The program in `llvm/utils/clang-retro/superh-dsp` does a DSP calculation
with a repeat loop. `run.sh` assembles it with `llvm-mc` and with GNU `as`
for each DSP CPU and each byte order. The bytes must be the same. Then it
runs the program in the GNU SuperH simulator and compares the output.

The tests `llvm/test/MC/SuperH/sh4a-insns.s`,
`llvm/test/MC/SuperH/sh2a-insns.s`, `llvm/test/MC/SuperH/dsp-insns.s`,
`llvm/test/MC/SuperH/sh4al-dsp-insns.s`,
`llvm/test/MC/Disassembler/SuperH/sh4a.txt`,
`llvm/test/MC/Disassembler/SuperH/sh2a.txt`,
`llvm/test/MC/Disassembler/SuperH/dsp.txt` and
`llvm/test/MC/Disassembler/SuperH/sh4al-dsp.txt` keep examples of each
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
(`EF_SH1` to `EF_SH4A`, `EF_SH2A`, `EF_SH2A_NOFPU`, `EF_SH_DSP`,
`EF_SH3_DSP`, `EF_SH4AL_DSP` and `EF_SHJ2`). `llvm-objdump` uses these
flags to select the CPU of an object.
