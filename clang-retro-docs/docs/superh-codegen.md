# SuperH code generation

This page tells how the SuperH back end makes code. For an overview, refer
to [SuperH](superh.md).

## ABI

The back end uses the GCC SuperH ABI. clang and GCC objects can call each
other.

### Types

| Type | Size | Alignment |
| --- | --- | --- |
| `char`, `short`, `int`, `long`, pointers | 1, 2, 4, 4, 4 | the size |
| `long long` | 8 | 4 |
| `float` | 4 | 4 |
| `double` | 8 (4 with `-m2e`, `-m3e`, `-m4-single-only`) | 4 |
| `long double` | 8 (the same format as a 64-bit `double`) | 4 |
| `wchar_t` | 4 (`long`) | 4 |

### Registers

- `r0` to `r7` are temporary registers. `r8` to `r14` are saved by the
  called function. `r15` is the stack pointer. `r14` is the frame pointer
  when the function has one.
- `pr` holds the return address. The called function saves it.
- `fr0` to `fr11` are temporary registers. `fr12` to `fr15` are saved by
  the called function.

### Arguments and results

- The first four words of integer arguments go in `r4` to `r7`. Other
  arguments go on the stack.
- With an FPU, `float` arguments go in `fr4` to `fr11`. On a little-endian
  SH-4, the registers of each pair change places: the first `float`
  argument goes in `fr5`, the second in `fr4`.
- With a double-precision FPU, `double` arguments go in `dr4` to `dr10`.
- An integer result goes in `r0` (and `r1`). A `float` result goes in
  `fr0`. A `double` result goes in `dr0`. A complex result goes in
  `fr0`/`fr1` or `dr0`/`dr2`.
- A structure of 1, 2, 4 or 8 bytes with an alignment of its size (at most
  4) is the same as an integer. A structure with one `float` or `double`
  member is the same as that member when there is an FPU.
- Other structures are returned in memory. The caller gives the address in
  `r2`. As arguments, they go in words in the integer registers and on the
  stack.

### Variable arguments

Without an FPU, `va_list` is a pointer. The called function saves the
unnamed `r4` to `r7` just below the stack arguments.

With an FPU, `va_list` is the GCC structure of five pointers:

```c
typedef struct {
  void *__va_next_o, *__va_next_o_limit;
  void *__va_next_fp, *__va_next_fp_limit;
  void *__va_next_stack;
} va_list;
```

The called function saves the unnamed FP registers, then the unnamed
integer registers, in one area. `va_arg` aligns a `double` to 8 bytes by
its address, as GCC does. Thus the back end aligns the save area at run
time, with the same rule as GCC.

### FPSCR mode

The SH-4 FPU has one set of instructions for `float` and for `double`. The
`FPSCR.PR` bit selects the precision. With `-m4`, `PR` is 1 (double) at
each call and return. With `-m4-single`, `PR` is 0 (single). The
`superh-fpscr-mode` pass changes `PR` before each FP instruction that needs
the other precision. It sets the ABI mode again before each call and
return. On the SH-4A, the change is `fpchg`. On the SH-4, the change is
`sts fpscr`, an `xor` of the `PR` bit and `lds fpscr`.

## Passes

| Pass | Function |
| --- | --- |
| Instruction selection | Makes the instructions from the patterns in `SuperHPatterns.td`. |
| `superh-fixed-regs` | Changes the operands that must be in `r0` or `fr0` to the physical register, with copies. This prevents register allocation failures. |
| `superh-fpscr-mode` | Sets the `FPSCR.PR` mode for each FP instruction. |
| `superh-cp-islands` | Puts the constants in literal pools in the code, and makes the branches that are out of range longer. |
| `superh-delay-slot-filler` | Moves an instruction into the delay slot of each branch, call and return. If no instruction is safe, it puts a `nop`. |

### Literal pools

The SuperH loads constants with PC-relative loads. `mov.w` reaches 510
bytes forward and `mov.l` and `mova` reach 1,020 bytes forward. The pass
puts a pool after a block that does not fall through. If no such block is
in range, it splits the block and adds a `bra` over the pool. In a pool,
the 2-byte entries come first, because `mov.w` has the shorter range.

### Branches

`bt` and `bf` reach 256 bytes. `bra` and `bsr` reach 4 KB. The pass makes a
conditional branch that is out of range into an inverted branch over a
`bra`. It makes a `bra` that is out of range into a `jmp` through `r0`.

### Delay slots

The filler looks at the instructions before the branch (at most 16, the
`-superh-delay-slot-window` option). It moves the first instruction that is
safe. An instruction is safe when it is 2 bytes, has no side effects, is
not a PC-relative load, and has no dependency on the instructions between
it and the branch, or on the branch. `-disable-superh-delay-slot-filler`
stops the pass.

## Relocations

GNU `ld` reads the addend of `R_SH_DIR32`, `R_SH_REL32`, `R_SH_GOT32`,
`R_SH_PLT32`, `R_SH_GOTOFF`, `R_SH_GOTPC` and the TLS relocations from the
relocated field. It ignores `r_addend`. Thus the assembler writes the
addend in the field and sets `r_addend` to 0, as GNU `as` does. lld adds
the value in the field to `r_addend` for these relocations.

## Not done yet

- Position-independent code (`-fPIC`).
- The optimizations of the plan: `bt/s` and `bf/s`, `dt` loops,
  post-increment and pre-decrement addressing, `fmov.d` pairs with
  `FPSCR.SZ`, `bsr` calls, and a scheduling model.

## Tests

| Tests | Folder |
| --- | --- |
| Code generation | `llvm/test/CodeGen/SuperH` |
| Assembler | `llvm/test/MC/SuperH` |
| Disassembler | `llvm/test/MC/Disassembler/SuperH` |
| clang | `clang/test/CodeGen/superh-*.c`, `clang/test/Driver/superh-*.c`, `clang/test/Preprocessor/superh-*.c` |
| Programs in `qemu-sh4` | `llvm/utils/clang-retro/superh-qemu` |

The `qemu-sh4` tests build each program with GCC and with clang (`-O0` and
`-O2`) and compare the output. The `split` test links the clang and GCC
objects in each mix, to check the ABI. To run them, install
`gcc-sh4-linux-gnu`, `libc6-dev-sh4-cross` and `qemu-user`, then:

```sh
CLANG=build/bin/clang llvm/utils/clang-retro/superh-qemu/run.sh
```

The `clang-retro SuperH tests` workflow runs all these tests.
