# SuperH (SH-3, SH-4)

The fork has a backend for the Hitachi and Renesas SuperH architecture
(`llvm/lib/Target/SuperH`). It comes from the
[KitsunebiGames/llvm-project](https://github.com/KitsunebiGames/llvm-project)
fork, branch `sh4`, by Luna Nielsen. The same code is in review upstream
as [llvm-project PR 181287](https://github.com/llvm/llvm-project/pull/181287).
The backend is experimental: build it with
`-DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=SuperH`.

The SH-4 is the CPU of the Sega Dreamcast and of many Windows CE
devices. The SH-3 is the CPU of earlier Windows CE devices.

## Triples

The architecture name gives the ISA level and the byte order:

| Name | ISA | Byte order |
| --- | --- | --- |
| `sh1el`, `sh1eb` | SH-1 | little, big |
| `sh2el`, `sh2eb`, `sh2ael`, `sh2aeb`, `sh2eel`, `sh2eeb` | SH-2, SH-2A, SH-2E | little, big |
| `sh3el`, `sh3eb`, `sh3eel`, `sh3eeb` | SH-3, SH-3E | little, big |
| `sh4el`, `sh4eb`, `sh4ael`, `sh4aeb` | SH-4, SH-4A | little, big |

A name must end in `el` or `eb` (or `l` or `b`). Give the CPU with
`-mcpu=` (`sh1`, `sh2`, `sh2e`, `sh2a`, `sh3`, `sh3e`, `sh4`, `sh4a`).

## Use

Compile to assembly or to an ELF object file:

```sh
llc -mtriple=sh4el-unknown-elf -mcpu=sh4 prog.ll -o prog.s
llc -mtriple=sh4el-unknown-elf -mcpu=sh4 -filetype=obj prog.ll -o prog.o
```

Assemble a file:

```sh
llvm-mc -triple=sh4el-unknown-elf -mcpu=sh4 -filetype=obj prog.s -o prog.o
```

The objects link with GNU `ld` (`sh4-linux-gnu-ld`, `sh-elf-ld`) and with
GCC objects.

## ABI

The backend uses the GCC SuperH ABI:

- `int`, `long` and pointers are 32 bits.
- The first four integer arguments are in `r4` to `r7`. The result is in
  `r0` (and `r1`).
- With an FPU, the first eight `float` arguments are in `fr4` to `fr11`.
  The `float` result is in `fr0`.
- `r8` to `r14` are saved by the called function. `r15` is the stack
  pointer. `pr` holds the return address.
- Comments in assembly start with `!`. Alignment directives give a power
  of two, as in GNU `as` for SH.

## Status

The import is the first phase of the
[SuperH plan](https://claude.ai/artifact/TJvAG1hyuiR47tNCjzqTot).

Works:

- Integer arithmetic, logic, shifts, compares and `select`, loads and
  stores of 8, 16 and 32 bits, global addresses through constant pools,
  calls, branches and loops.
- `float` arithmetic in the FPU registers.
- ELF object files with `R_SH_DIR32` relocations, the same bytes as GNU
  `as` for the code that the compiler makes.

Not done yet:

- 64-bit integers, varargs and `double` arguments.
- The `FPSCR` precision mode. GCC code for `-m4` keeps `FPSCR.PR` set
  (double precision) at function boundaries, so `float` code from this
  backend gives wrong results when GCC code calls it.
- The assembler accepts 19,545 of the 49,561 SH-4 instruction encodings
  that do not use a PC-relative operand. `fipr`, `fsca` and `ftrv` have
  wrong encodings for registers other than the first.
- No disassembler.
- lld knows only `R_SH_DIR32` and `R_SH_REL32` for static links.
- Delay slots are filled only from the instructions before a branch.

## Tests

The tests are in `llvm/test/CodeGen/SuperH` and `llvm/test/MC/SuperH`.
The `clang-retro SuperH tests` workflow runs them. The expected
encodings in `llvm/test/MC/SuperH/sh4-encodings.s` come from GNU `as`.

```sh
ninja -C build llc llvm-mc FileCheck not count
build/bin/llvm-lit llvm/test/CodeGen/SuperH llvm/test/MC/SuperH
```
