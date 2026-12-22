# SuperH (SH-1 to SH-5, SH-2A, SH-DSP and J2)

The fork has a back end for the Hitachi and Renesas SuperH architecture
(`llvm/lib/Target/SuperH`). The back end is experimental. To build it, use
`-DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=SuperH`.

The SH-4 is the CPU of the Sega Dreamcast and of many Windows CE devices.
The SH-3 is the CPU of earlier Windows CE devices. The SH-2A is a
microcontroller CPU with 32-bit instructions and a double-precision FPU.
The SH-DSP CPUs (SH-DSP, SH3-DSP and SH4AL-DSP) have a DSP unit in place
of the FPU. The J-core J2 is an open-source SH-2 with the dynamic shifts of
the SH-3 and a compare-and-swap instruction (`cas.l`). The SH-5 has two
modes: SHcompact runs the SH-4 instructions, and SHmedia has its own 32-bit
instructions with 64 general registers of 64 bits.
For Windows CE on SuperH, see [Windows CE on SuperH](superh-wince.md).

The first version came from the
[KitsunebiGames/llvm-project](https://github.com/KitsunebiGames/llvm-project)
fork (branch `sh4`, by Luna Nielsen). The fork then replaced the
instruction tables, the assembler, the disassembler and the code generator.

## Triples and CPUs

The architecture name gives the ISA level and the byte order:

| Name | ISA |
| --- | --- |
| `sh1`, `sh2`, `sh2a`, `sh2e` | SH-1, SH-2, SH-2A, SH-2E |
| `sh3`, `sh3e` | SH-3, SH-3E |
| `sh4`, `sh4a` | SH-4, SH-4A |
| `sh5`, `sh64` | SH-5 in SHcompact mode, with the SH-5 ABI |
| `sh` | the generic CPU (SH-1 instructions) |

A name with no suffix, or with the suffix `l` or `el`, is little endian.
The suffix `b` or `eb` is big endian. For example, `sh4-unknown-elf` and
`sh4el-unknown-elf` are the same target. Thus `sh64-unknown-elf` is
little endian. GCC `sh64-elf` is big endian: use `sh5eb-unknown-elf` for
it.

clang accepts the GCC options:

| Option | CPU and FPU |
| --- | --- |
| `-m1`, `-m2`, `-m3` | SH-1, SH-2, SH-3. No FPU. |
| `-m2e`, `-m3e` | SH-2E, SH-3E. Single-precision FPU. `double` is 32 bits. |
| `-m4` | SH-4. The FPU is in double-precision mode at calls. |
| `-m4-single` | SH-4. The FPU is in single-precision mode at calls. |
| `-m4-single-only` | SH-4. `double` is 32 bits. |
| `-m4-nofpu` | SH-4. No FPU. |
| `-m4a`, `-m4a-single`, `-m4a-single-only`, `-m4a-nofpu` | The same for the SH-4A. |
| `-m2a`, `-m2a-single`, `-m2a-single-only`, `-m2a-nofpu` | The same for the SH-2A. GCC permits only big endian for the SH-2A. |
| `-m4al` | SH4AL-DSP: the SH-4A with the DSP. No FPU. |
| `-mj2` | J-core J2. No FPU. |
| `-m5-compact` | SH-5 in SHcompact mode, with the SH-5 ABI. The FPU is in single-precision mode at calls. This option selects the `sh5` triple. |
| `-m5-compact-nofpu` | The same with no FPU. |
| `-m5-32media` | SH-5 in SHmedia mode, with the 32-bit SH-5 ABI. This option selects the `sh5` triple. |
| `-m5-32media-nofpu` | The same with no FPU. |
| `-mb`, `-ml` | Big endian, little endian. |

On a triple with no OS (for example `sh4-unknown-elf`), C names get a `_`
prefix, as with GCC `sh-elf`. Refer to
[SuperH code generation](superh-codegen.md#symbol-names).

`-mcpu=` also accepts `sh2a-nofpu`, `j2`, `sh5`, `sh-dsp`, `sh3-dsp`, `sh4al-dsp`,
`sh7091` (Dreamcast), `sh7750`, `sh7751` and `sh7780`. The code generator
uses the base CPU for the DSP CPUs (SH-2, SH-3 or SH-4A with no FPU). It
does not use the DSP instructions. Write DSP code in assembly.

## Use

```sh
clang --target=sh4-unknown-elf -O2 -c prog.c -o prog.o
llvm-mc -triple=sh4-unknown-elf -mcpu=sh4 -filetype=obj prog.s -o prog.o
```

The objects link with GNU `ld` and with GCC objects. The ABI is the GCC
SuperH ABI.

## Status

- The assembler and the disassembler accept all the SH-1 to SH-4A, SH-2A,
  SH-DSP and J2 instructions. They give the same bytes and text as GNU
  binutils for all 65,536 16-bit encodings on each CPU, for 786,432 32-bit
  SH-2A encodings and for 529,408 32-bit DSP encodings. Refer to
  [SuperH assembler](superh-assembler.md).
- The assembler and the disassembler accept all the SH-5 SHmedia
  instructions (`-mcpu=sh5 -mattr=+shmedia`, or `.mode SHmedia`). They
  give the same bytes and text as GNU binutils 2.30, the last release with
  the SH-5. The object files have the same SHmedia relocations, symbol
  flags and code ranges (`.cranges`) as GNU, so the GNU linker can link
  them.
- The code generator makes SHcompact code for the SH-5
  (`-m5-compact`), with the SH-5 ABI of GCC 6. All argument types,
  including 64-bit integers, structures and variable arguments, link and
  run with GCC objects. The SHcompact call trampolines are in compiler-rt
  (our own code). Refer to
  [SuperH code generation](superh-codegen.md#sh-5-shcompact).
- The code generator makes SHmedia code for the SH-5 (`-m5-32media`):
  all the argument types, including `float`, `double`, structures and
  variable arguments, and switch tables. The code links and runs with GCC
  objects. Loop optimizations bring its instruction count near the GCC
  `-O2` count. Refer to
  [SuperH code generation](superh-codegen.md#sh-5-shmedia).
- The code generator makes code for all the CPUs. It uses the GCC ABI,
  including `long long`, `double`, structures, complex numbers and
  `va_arg`. Programs built with clang and GCC objects run correctly in
  `qemu-sh4` (SH-4, SH-4A) and in the GNU SuperH simulator (SH-2A).
- Position-independent code (`-fPIC`) is not supported yet. Use
  `-fno-pic`.
- The SH-1 and SH-2 shifts by a variable count and the divisions need
  run-time functions from `libgcc`. The SH-2A has instructions for them.

## More information

- [SuperH code generation](superh-codegen.md): the ABI, the passes, the
  optimizations and the tests.
- [SuperH assembler](superh-assembler.md): the instructions, the
  relocations and the checks against GNU binutils.
- The [SuperH plan](https://claude.ai/artifact/TJvAG1hyuiR47tNCjzqTot).
