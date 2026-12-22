# SuperH assembler

This page tells about the SuperH integrated assembler and disassembler. For
an overview, refer to [SuperH](superh.md).

## Instructions

The instruction tables (`SuperHInstrInfo.td`, `SuperHInstrFPU.td`,
`SuperHInstrSH2A.td`, `SuperHInstrDSP.td` and `SuperHInstrSHmedia.td`) have
all the SH-1, SH-2, SH-2E, SH-3, SH-3E, SH-4, SH-4A, SH-2A, SH-DSP and SH-5
instructions. Each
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

## SH-5 instructions

The CPU `sh5` has two modes. In SHcompact mode, it has the SH-4
instructions with the double-precision FPU. In SHmedia mode, it has a
different set of 32-bit instructions. The table
`SuperHInstrSHmedia.td` has all 220 SHmedia instructions and 15 alias names
that GNU `as` accepts (for example `beq` for `beq/l`, and `pt` for
`pta`). A branch name with `/l` or `/u` gives the prediction bit (likely or
unlikely). The name with no suffix is the same as `/l`.

The assembler starts in SHcompact mode. To start in SHmedia mode, use
`-mattr=+shmedia` (GNU `as --isa=shmedia`). The directives `.mode SHmedia`
and `.mode SHcompact` change the mode. `.mode SHmedia` aligns to 4 bytes
with SHcompact `nop` words. GNU `as` does not align: an SHmedia instruction
that is not on a 4-byte boundary does not run, so do not use such code.
The disassembler uses SHmedia mode with `--mattr=+shmedia`.

The SHmedia syntax is the GNU syntax:

- The operands come before the destination: `add r1,r2,r3` writes
  `r1 + r2` to `r3`.
- An immediate has no `#`. The assembler also accepts a `#`.
- A load or a store gives the base register and the displacement:
  `ld.l r4,8,r5`. The displacement is in bytes. It must be a multiple of
  the access size.
- The registers are `r0` to `r63`, `fr0` to `fr63`, `dr0` to `dr62`
  (even), `fp0` to `fp62` (pairs of single registers, even), `fv0` to
  `fv60` (multiples of 4), `mtrx0`, `mtrx16`, `mtrx32` and `mtrx48`, and the
  branch target registers `tr0` to `tr7`.
- `getcon` and `putcon` take a control register name (`sr`, `ssr`,
  `pssr`, `intevt`, `expevt`, `pexpevt`, `tra`, `spc`, `pspc`, `resvec`,
  `vbr`, `tea`, `dcr`, `kcr0`, `kcr1`, `ctc`, `usr`) or `cr0` to `cr63`.
- `pta`, `ptb` and `pt` take a label or `.+N` in the same section.
  The field is the offset divided by 4.

Each SHmedia instruction is one 32-bit word. In big-endian mode, the high
byte comes first. In little-endian mode, the whole word is little endian.
Some instructions with one source register (for example `fmov.s`, `fabs.s`
and `fsqrt.d`) have two fields for that register. The assembler writes the
register in both fields, as GNU `as` does. The disassembler reads only the
first field.

GNU `objdump` 2.30 prints some register numbers that are not registers:
an odd `dr` or `fp` number, an `fv` number that is not a multiple of 4,
and an `mtrx` number that is not a multiple of 16. GNU `as` does not accept
these names. The disassembler shows these words as not valid.

The ELF flag is `EF_SH5` (10).

### SHmedia symbols and relocations

The assembler does these steps as GNU `as` 2.30 does, so that the objects
link with GNU `ld`:

- A label in SHmedia code gets `STO_SH5_ISA32` in `st_other`. The address
  of SHmedia code has bit 0 set. For a global label, the linker adds 1. For
  a local label, the assembler adds 1 to the value, for example in
  `.long label` and in the addend of a relocation to the section.
- `movi` with a constant from -32768 to 32767 is one instruction. With a
  larger 32-bit constant, or with a symbol, it becomes `movi` and `shori`
  (`R_SH_IMM_MEDLOW16` and `R_SH_IMM_LOW16`). A symbol defined with `.set`
  to a small constant gives one `movi`. A difference of labels always gives
  two instructions, also if the value is small.
- `movi (x >> 16) & 65535,rN` and `shori x & 65535,rN` select a 16-bit part
  of a value (`R_SH_IMM_LOW16`, `R_SH_IMM_MEDLOW16`, `R_SH_IMM_MEDHI16`,
  `R_SH_IMM_HI16`). With `x - .`, the relocation is PC-relative
  (`R_SH_IMM_*_PCREL`). `shori sym,rN` gives `R_SH_IMMU16`.
- `pta`, `ptb` and `pt` to a local label in the same section are one
  instruction. To a global symbol or to a symbol in a different section,
  each one becomes three instructions:
  `movi ((sym - 8 - .) >> 16) & 65535,r25`, `shori (sym - 4 - .) & 65535,r25`
  and `ptrel r25,trN`. These instructions change `r25`.
- A section with more than one type of contents (SHmedia code, SHcompact
  code, data in SHmedia mode) gets entries in the section `.cranges` and the
  section flag `SHF_SH5_ISA32_MIXED` (0x20000000). Each entry has the start
  address (4 bytes), the size (4 bytes) and the type (2 bytes: 1 data, 2
  SHcompact, 3 SHmedia). A section with only SHmedia code gets the flag
  `SHF_SH5_ISA32` (0x40000000).

These items are not done yet: `datalabel`, the 64-bit ABI (`--abi=64`), and
`R_SH_PT_16` (GNU `as --no-expand`).

The tests `llvm/test/MC/SuperH/shmedia-insns.s`,
`llvm/test/MC/SuperH/shmedia-errors.s`,
`llvm/test/MC/SuperH/shmedia-mode.s`,
`llvm/test/MC/SuperH/shmedia-relocs.s` and
`llvm/test/MC/Disassembler/SuperH/shmedia.txt` keep the bytes of each
instruction, with the GNU bytes.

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
| `sh5` (SHcompact) | 59,033 | 0 |
| `sh5` (SHmedia) | 31,029 of 1,081,344 test words | 0 |

The 32-bit test (12 first words with all 65,536 second words) compares
1,561,107 instructions for `sh2a` and 1,528,971 for `sh2a-nofpu`, with 0
differences.

The DSP test (`dsp32` mode) uses 8 first words of parallel instructions,
each with all 65,536 second words. It also uses all the first words from
`0xf800` to `0xfbff`, each with 5 second words. It compares 70,421
instructions for `sh-dsp` and `sh3-dsp`, and 163,621 for `sh4al-dsp`, with
0 differences. For `sh-dsp` and `sh3-dsp`, GNU `objdump` shows 3,120
`sh4al-dsp` instructions. Both assemblers refuse them for these CPUs.

GNU binutils 2.33 removed the SH-5. For the SH-5, the script uses GNU
binutils 2.30 for the target `sh64-elf` (configured with
`--enable-obsolete`). Set `GNU_PREFIX` to the prefix of its tools. CI
builds this binutils from the GNU source with
`llvm/utils/clang-retro/superh-sh5/build-tools.sh` and keeps it in its
cache.

- The `half` mode with the CPU `sh5` checks SHcompact. GNU `objdump` 2.30
  has two differences from newer releases. It prints the unsigned 8-bit
  immediates of `and`, `or`, `xor`, `tst` and `trapa` from 128 to 255 as
  -128 to -1. The script changes this text to the newer form. It also
  prints `stc`, `stc.l`, `ldc` and `ldc.l` with `r5_bank` to `r7_bank` for
  96 words where bit 7 is 0. These words are not valid, and the script does
  not use them.
- The `media` mode checks SHmedia. A full sweep of the 32-bit words is too
  large. The script uses all 16,384 values of the opcode bits (31-26,
  19-16 and 3-0), each with 66 sets of values in the operand fields. The
  test words include all 220 instructions. GNU `as` refuses a `ptb` to an
  SHmedia label, so the second step does not assemble `ptb`. The first step
  checks it.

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
| `R_SH_IMM_LOW16`, `R_SH_IMM_MEDLOW16`, `R_SH_IMM_MEDHI16`, `R_SH_IMM_HI16` and the `_PCREL` forms | SHmedia `movi` and `shori` with a 16-bit part of a value. |
| `R_SH_IMMS16`, `R_SH_IMMU16` | SHmedia `movi` and `shori` with a symbol and no part. |

The assembler writes the addend of the 32-bit relocations in the relocated
field and sets `r_addend` to 0, as GNU `as` does. GNU `ld` uses only the
value in the field.

The ELF header flags (`e_flags`) give the CPU, with the GNU values
(`EF_SH1` to `EF_SH4A`, `EF_SH2A`, `EF_SH2A_NOFPU`, `EF_SH_DSP`,
`EF_SH3_DSP`, `EF_SH4AL_DSP`, `EF_SHJ2` and `EF_SH5`). `llvm-objdump` uses these
flags to select the CPU of an object.
