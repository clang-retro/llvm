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
| `double` | 8 (4 with `-m2e`, `-m3e`, `-m4-single-only`, `-m2a-single-only`) | 4 |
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
- On the SH-4 and the SH-2A, an argument that goes on the stack does not
  use the remaining argument registers. Thus a later small argument can
  still go in a register. Before the SH-4, the first argument on the stack
  uses all the remaining registers. GCC has the same rules.
- An integer result goes in `r0` (and `r1`). A `float` result goes in
  `fr0`. A `double` result goes in `dr0`. A complex result goes in
  `fr0`/`fr1` or `dr0`/`dr2` when the FPU has the type.
- A 16-byte complex result that does not go in the FPU registers goes in
  `r0` to `r3`. Examples are `_Complex double` without a double-precision
  FPU, and `_Complex long long`. GCC does the same.
- A structure of 1, 2, 4 or 8 bytes with an alignment of its size (at most
  4) is the same as an integer. A structure with one `float` or `double`
  member is the same as that member when there is an FPU.
- Other structures are returned in memory. The caller gives the address in
  `r2`. As arguments, they go in words in the integer registers and on the
  stack.

### Symbol names

On the bare-metal ELF targets (no OS in the triple, for example
`sh4-unknown-elf` and `sheb-unknown-elf`), the compiler puts `_` before
each C name, as GCC `sh-elf` does. Thus `main` is `_main` in the object
file. The KallistiOS (Dreamcast) and newlib `sh-elf` libraries use this
rule. clang defines `__USER_LABEL_PREFIX__` as `_`. The data layout uses
the mangling mode `m:_`.

On Linux and the BSDs, the names do not change.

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

### Multiply and add

With an FPU, a `float` multiply and add (`a * b + c`) is one `fmac`
instruction. With no FPU, it is a call to `__mulsf3` and a call to
`__addsf3`. It is not a call to `fmaf`, because `fmaf` is in the math
library and is slower.

## SH-DSP

The code generator uses the base CPU for `sh-dsp` (SH-2), `sh3-dsp` (SH-3)
and `sh4al-dsp` (SH-4A with no FPU). It does not use the DSP instructions.
The object file has the DSP ELF flags.

## J2 atomic operations

On the J2, the atomic operations of 32 bits and less are instructions, not
library calls:

- An aligned load or store is atomic. It is a usual `mov`.
- A 32-bit compare-and-swap is one `cas.l`. The address goes in `r0`.
  `cas.l` sets T, so the success bit is `movt` with no compare.
- A read-modify-write operation (for example `atomicrmw add`) is a loop:
  a `cas.l` and a `bf` to the start of the loop. The atomic expand pass
  makes the loop. The peephole pass removes `movt` and `cmp/eq #1,r0`
  before the branch, because T is already the result of `cas.l`.
- An 8-bit or 16-bit operation uses `cas.l` on the aligned 32-bit word,
  with a mask.

A fence only stops the compiler from moving memory operations, as on the
other CPUs.

## SH-2A

On the SH-2A, the code generator uses these instructions:

| Instructions | Use |
| --- | --- |
| `movi20`, `movi20s` | Constants of 20 bits, and of 20 bits shifted left by 8. They replace literal pool loads and two-instruction sequences. |
| `mov.b`, `mov.w`, `mov.l` with a 12-bit displacement | Loads and stores with a displacement that the 16-bit forms do not reach, and stack slots far from the stack pointer. The 16-bit forms come first when they fit. |
| `movu.b`, `movu.w` | Zero-extending loads, also with a zero displacement. They replace a load and an `extu`. |
| `fmov.s` with a 12-bit displacement | `float` loads and stores, and `float` spills. |
| `divs`, `divu` | `int` division and remainder, as GCC does. There is no call to `__sdivsi3`. |
| `mulr` | `int` multiply without `MACL`. |
| `shad`, `shld` | Shifts by a variable count, as on the SH-3. |
| `bset`, `bclr` | Set or clear one of bits 0 to 7, without `r0`. |
| `movrt` | The inverse of `T` as an integer. |
| `jsr/n`, `rts/n` | A call or a return that has no instruction for its delay slot. They replace `jsr` or `rts` and a `nop`. |

## SH-5 (SHcompact)

With `-m5-compact`, the code generator makes SH-4 code for the SHcompact
mode of the SH-5, with the 32-bit SH-5 ABI of GCC 6 (`sh64-elf
-m5-compact`). This ABI is not the SH-4 ABI:

| Item | SH-5 ABI |
| --- | --- |
| Types | `long long`, `double` and `long double` are aligned to 8 bytes. The stack is aligned to 8 bytes. |
| Argument slots | Each argument takes one 8-byte slot. The first eight slots are `r2` to `r9`. The other slots are on the stack. A value of 4 bytes or less is at offset 4 of a stack slot on a big-endian CPU, and at offset 0 on a little-endian CPU. |
| Floating-point arguments | A `float` or a `double` goes in `fr0` to `fr11` (`dr0` to `dr10`), and its slot is not used. Each argument takes a pair. The next `float` takes the free half of the last pair. When the FPU registers are full, the argument uses its slot. |
| Results | `r2`, `fr0` or `dr0`. |
| Structure result | The address is in `r2`, the first slot. |
| Callee-saved registers | `r10` to `r14`, `fr12` to `fr15`. `r8` and `r9` are argument registers. |
| FPU mode | `FPSCR.PR` is 0 (single precision) at function boundaries, as with `-m4-single`. |
| Addresses | No `@(r0,rn)` addressing. The SH-5 adds the two 64-bit registers, so the sum of two 32-bit values can be outside the address space. GCC does the same. |

### SHcompact trampolines

SHcompact code can only write the low 32 bits of a register. The SH-5 ABI
passes some values in the full 64-bit registers: a `long long`, a `double`
in a general register (with no FPU, after six `double` arguments, or as a
variable argument), a structure, and a 64-bit result. SHcompact code moves
these values through memory, and three SHmedia routines move them between
memory and the 64-bit registers. The routines have the names and the
interface that GCC uses, so objects from GCC and from clang can use the
same routines.

| Routine | Use |
| --- | --- |
| `__GCC_shcompact_call_trampoline` | The caller puts the callee in `r0` and the cookie in `r1`, then calls the routine. The routine loads the registers that the cookie names and jumps to the callee. With bit 0 of the cookie, it keeps the return address in `r10` and splits the 64-bit result into `r2` and `r3`. Thus such a call changes `r10`. |
| `__GCC_shcompact_incoming_args` | The prologue puts the cookie in `MACH` and the address of a save area in `MACL`, then calls the routine. The routine stores the registers that the cookie names in the save area. It changes only `r0`, `MACH`, `MACL` and `PR`. |
| `__GCC_shcompact_return_trampoline` | A function with a 64-bit result puts it in `r2` and `r3` and jumps to the routine (`jmp @r0`) after its epilogue. The routine joins the two words into the 64-bit `r2` and returns to `PR`. |

On a big-endian CPU, the high word is in `r2`. On a little-endian CPU, the
low word is in `r2`.

The cookie has a field for each argument register:

| Bits | Field |
| --- | --- |
| 31-29, 28-26, 25-23, 22-20 | `r2`, `r3`, `r4`, `r5` (3 bits) |
| 19-16, 15-12, 11-8, 7-4 | `r6`, `r7`, `r8`, `r9` (4 bits) |
| 3-1 | N: the last N argument registers come from the stack (call) or go to the stack (incoming). |
| 0 | Split or join a 64-bit result. |

| Field value | Call trampoline | Incoming-argument routine |
| --- | --- | --- |
| 0 | No change. | No change. |
| 1 | Load the register from the stack (pop 8 bytes). | Store the register after the groups. |
| 2 | The register holds an address. Put the address + 8 in the next register, then load the register from the address. | Store the register. It is a part of a group that continues in the next register. |
| 3 | The register holds an address. Load the register from it. | Store the register. It is the last part of a group. |
| 4 + k | Copy the register from `dr(2k)` (GCC calls to functions without a prototype only). | Not used. |

The incoming-argument routine stores each register in 8 bytes, from the
start of the save area: first the groups (fields 2 and 3; the first
register of a group gets the address of the group), then the registers with
field 1, then the last N registers. Thus the registers with field 1 and the
last N registers are just below the stack arguments, as if the caller had
pushed them.

clang uses the cookies as follows:

- A value of more than 4 bytes in general registers goes as a memory image.
  The caller writes the image to a frame object (aligned to 8 bytes) and
  puts its address in the first register (fields 2, ..., 2, 3). The callee
  uses the same fields: it gets the address of the stored words.
- A structure that goes partly in registers: the caller writes the first
  words to a frame object (fields 2, ..., 2, 3) and the other words to the
  first stack slots. The callee stores the registers with N, so the
  structure is one block below the stack part.
- A function with variable arguments stores the unnamed argument registers
  with N. `va_list` is a pointer to the 8-byte slots. A value of less than 8
  bytes is at the end of its slot on a big-endian CPU.
- A structure of 8 bytes or less goes as an integer that holds its bytes
  (clang gives it an integer type of its size). Thus it is at the low end of
  the 64-bit register. A structure with one `float` or `double` member goes
  like the member. A larger structure is returned in memory.

The routines are in `compiler-rt/lib/builtins/superh/sh5_trampolines.S`.
They are our own code. They do not come from `libgcc`. The interface comes
from the GCC compiler (`gcc/config/sh/sh.h`, the description of
`call_cookie`) and from tests against GCC objects. Link the routines with
each SH-5 program, for example as a part of the compiler-rt builtins
(architecture `sh5`).

Limits:

- Calls to functions without a prototype do not copy `float` and `double`
  arguments to the general registers, as GCC does (field 4 + k).
- Complex numbers are not checked against GCC.

To check the ABI, `llvm/utils/clang-retro/superh-sh5` builds random
argument lists with GCC 6.5 and with clang, links them in each mix with
the trampolines and runs them in the GNU SH-5 simulator. The lists have
integers, `long long`, pointers, `float`, `double`, structures of 1 to 40
bytes and variable arguments. Refer to [Tests](#tests).

## SH-5 (SHmedia)

`-m5-32media` makes SHmedia code: the 32-bit instructions of the SH-5,
with 64 general registers of 64 bits. The ABI is the 32-bit SH-5 ABI of
GCC 6 (`sh64-elf -m5-32media`).

| Item | SHmedia ABI |
| --- | --- |
| Integer arguments | `r2` to `r9`, then 8-byte stack slots. On a big-endian CPU, a 4-byte value is at offset 4 of its slot. |
| Floating-point arguments | The next free `fr0` to `fr11` for a `float`, the next free pair `dr0` to `dr10` for a `double`. A `float` uses the free odd half of a pair. The slot of the argument stays unused. When these registers are full, the argument uses its slot: the low 32 bits of the general register for a `float`, all 64 bits for a `double`, or the stack. These are the SHcompact rules. |
| Result | `r2`, `fr0` (`float`) or `dr0` (`double`) |
| Return address | `r18` |
| Callee-saved registers | `r10` to `r14`, `r18`, `r28` to `r35`, `r44` to `r59`, `fr12` to `fr15`, `fr36` to `fr63` |
| Frame pointer | `r14` |
| Stack pointer | `r15`. The stack stays aligned to 8 bytes. |
| Reserved registers | `r16`, `r17`, `r24` to `r27` (as GCC) and `r63` (always zero) |
| `int` values | An `int` is sign-extended to 64 bits in its register. The `.l` instructions (`add.l`, `sub.l`, `shlli.l`, `muls.l`) keep this rule. |

Code examples:

| Operation | Code |
| --- | --- |
| Call | `pt _f,tr0` then `blink tr0,r18` |
| Indirect call | `ptabs r0,tr0` then `blink tr0,r18` |
| Return | `ptabs r18,tr0` then `blink tr0,r63` |
| Address of a symbol | `movi ((_x >> 16) & 65535),r0` then `shori (_x & 65535),r0` |
| Copy | `add r2,r63,r3` |
| Branch | `pt .L1,tr0` then `bgt r2,r3,tr0` (also `beq`, `bne`, `bge`, `bgtu`, `bgeu`, `beqi`, `bnei`) |
| `float` constant | `movi 16320,r0`, `shori 0,r0` then `fmov.ls r0,fr0` (1.5) |
| `double` constant | `movi 1,r0`, `shlli r0,62,r0` then `fmov.qd r0,dr0` (2.0) |
| `int` to `float` | `fmov.ls r2,fr0` then `float.ls fr0,fr0` |
| `double` to `int` | `ftrc.dl dr0,fr0` then `fmov.sl fr0,r2` |
| Floating-point compare | `fcmpgt.d dr0,dr2,r2` (0 or 1). Also `fcmpeq`, `fcmpge` and `fcmpun`. |

The SHmedia code uses only the branch target register `tr0`. The
prologue saves each callee-saved general register with `st.q` (64 bits)
and each callee-saved floating-point pair with `fst.d`. GCC saves only the
low 32 bits of `r10` to `r14`. The two methods are compatible.

A structure of more than 8 bytes goes in its 8-byte words: first in the
next argument registers, then in the stack slots, as GCC does. The caller
copies the structure to an aligned object and loads the register words
with `ld.q`. The callee stores the register words in a save area just
below the incoming stack pointer, so that they continue into the stack
words. A variable-argument function stores its unnamed argument registers
in the same area, and `va_list` is a pointer to the next 8-byte slot. A
caller puts an unnamed `double` in a general register (all 64 bits).

A `switch` with five or more cases uses a jump table of block addresses.
The assembler sets bit 0 of each address (the SHmedia mode bit), and
`ptabs` and `blink` jump to the entry.

A 32-bit division uses the FPU, as GCC does: the operands become doubles,
`fdiv.d` divides them, and `ftrc` rounds the quotient toward zero. The
result is exact for all 32-bit operands. A remainder is a division, a
multiply and a subtract. A division by a constant is a multiply by its
reciprocal. A 64-bit division calls the compiler-rt routines `__divdi3`,
`__udivdi3`, `__moddi3` and `__umoddi3`. These routines compile in SHmedia
mode. `clzdi2.c` and `ctzdi2.c` call `__clzsi2` and `__ctzsi2` there,
because GCC makes `__builtin_clz` a call to `__clzdi2` on the SH-5 (the
function then calls itself).

SHmedia and SHcompact functions can call each other, directly and
through pointers, in the same program. The two modes use the same SH-5
argument registers: an SHcompact caller loads them through the
trampolines of compiler-rt, and an SHcompact callee reads them through
the same trampolines. The address of an SHmedia function has bit 0 set,
so `ptabs` and `blink` change the mode at the call and at the return.

With `-m5-32media-nofpu` (CPU `sh5-nofpu`), the floating-point operations
are calls to the soft-float routines of compiler-rt, as with the SH-4 with
no FPU. These routines compile in SHmedia mode. GCC returns the result of
a soft-float compare (`__ledf2` and the other compares) in a 64-bit
register, so `fp_compare_impl.inc` sets `CMP_RESULT` to `long long` for
`__SHMEDIA__`.

A 32-bit division with no FPU calls a GCC special routine, as
`gcc -mdiv=call` does: `__udivsi3` or `__sdivsi3_1`. The dividend is in
`r4`, the divisor is in `r5` and the quotient is in `r0`. The routine
changes only `r0`, `r1`, `r18`, `r20` to `r22` and `tr0` to `tr2` (GCC
names these registers in `sh.md`), so the values in the other registers
stay live across the call. `compiler-rt/lib/builtins/superh/shmedia_divsi3.S`
has the two routines. Each is a restoring division in 32 steps, with no
branches. In an SHmedia build of compiler-rt, this file replaces
`udivsi3.c`, `divsi3.c` and `superh/sdivsi3.c`, because their
`__udivsi3` uses the C convention. GCC objects that divide must use
`-mdiv=call`: the default of GCC (`-mdiv=inv`) uses the division table of
libgcc (`__div_table`), which compiler-rt does not have.

An alias of an SHmedia function (`.set`, or a C alias such as `__eqdf2`
of `__ledf2` in compiler-rt) gets the `STO_SH5_ISA32` flag of its target,
as with GNU as. Without the flag, a call through the alias runs the
SHmedia code in SHcompact mode.

SHmedia optimizations:

- Branch target loads out of loops. A loop with no call gets a target
  register (`tr1` to `tr4`) for each of its branch targets. The `pt`
  instructions go in the block before the loop, and the branches in the
  loop use these registers. The `pt` of an inner loop also goes before
  the outer loop. This is the last pass (`SuperHTargetLoads.cpp`), after
  the block layout. A loop with a call keeps its `pt` instructions,
  because a call can change `tr0` to `tr4`.
- Loop exit tests. A loop that steps through an array compares the
  address with the end address (`bne`), and has no separate counter, as
  GCC does. The cost model of the loop induction variables counts the
  instructions first, and the LoopTermFold pass runs when the target
  features include `+shmedia` (`-m5-32media` gives this feature).
- Multiply and add. `llvm.fmuladd.f32` (`a * b + c` in one C expression)
  is `fmac.s`. The GNU simulator rounds the product of `fmac.s`, so the
  result is the same as `fmul.s` and `fadd.s`. `fma()` must not round the
  product, so it calls `fmaf`.
- Multiply by a constant. A constant (2^n + 1) * 2^k or (2^n - 1) * 2^k
  is shifts and an add or a subtract (`x * 10` is `shlli.l`, `shlli.l`,
  `add.l`).

The code does not use the indexed loads and stores (`ldx`, `stx`). In
32-bit mode an address is a 32-bit value with a sign extension. The sum
of two such registers in `ldx` can be outside this range when the
32-bit sum overflows. GCC does not use them in 32-bit mode either.

With these optimizations, a test of four loops (sum, dot product, switch,
polynomial) on 1000 elements runs 630,000 instructions in the simulator.
The GCC 6.5 `-O2` code runs 623,000 instructions. Without the change to
the loop exit tests, the clang code ran 710,000 instructions.

The FPU has separate single-precision and double-precision instructions,
so the SHmedia code does not change `FPSCR`. An unsigned 32-bit
conversion uses the 64-bit conversion (`ftrc.dq`, `float.qd`). A select of
a floating-point value is `cmvne` on its bits. `fmod`, `fma`, `sin` and
the rounding functions are calls to the C library.

The SHmedia code and the GCC objects link and run together. The functions
of the SHmedia assembler, the `.cranges` section and the `STO_SH5_ISA32`
symbol flag are the same as for assembly code. Refer to
[SuperH assembler](superh-assembler.md).

Limits (later work):

- Complex numbers are not checked against GCC.

GCC 6.5 cannot make SHmedia code without a correction: GCC 6 inverted a
test in `sh_legitimate_constant_p`, and the compiler stops at each symbol
address. `build-tools.sh` corrects this defect. Refer to [Tests](#tests).

## Passes

| Pass | Function |
| --- | --- |
| Instruction selection | Makes the instructions from the patterns in `SuperHPatterns.td`. |
| `superh-fixed-regs` | Changes the operands that must be in `r0` or `fr0` to the physical register, with copies. This prevents register allocation failures. |
| `superh-fpscr-mode` | Sets the `FPSCR.PR` mode for each FP instruction. |
| `superh-cp-islands` | Puts the constants in literal pools in the code, and makes the branches that are out of range longer. |
| `superh-delay-slot-filler` | Moves an instruction into the delay slot of each branch, call and return. If no instruction is safe, it puts a `nop`, or on the SH-2A it uses `jsr/n` or `rts/n`. |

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

### Register scavenger

Frame index elimination needs a free register for a stack slot that is
far from the stack pointer. When no register is free, the register
scavenger keeps a register in `MACH` (`lds` and `sts`), if `MACH` is not in
use. Its emergency stack slot is above the outgoing argument area, and
`mov.l @(disp,r15)` reaches only 60 bytes. The emergency slot is the
second choice.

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
| Programs in `qemu-sh4` and in the GNU simulator | `llvm/utils/clang-retro/superh-qemu` |
| Comparison with GNU binutils | `llvm/utils/clang-retro/superh-isa` |
| SH-5 ABI against GCC 6.5 in the GNU SH-5 simulator | `llvm/utils/clang-retro/superh-sh5` |

The `qemu-sh4` tests build each program with GCC and with clang (`-O0` and
`-O2`) and compare the output. The `split` test links the clang and GCC
objects in each mix, to check the ABI. To run them, install
`gcc-sh4-linux-gnu`, `libc6-dev-sh4-cross` and `qemu-user`, then:

```sh
CLANG=build/bin/clang llvm/utils/clang-retro/superh-qemu/run.sh
```

qemu does not have the SH-2A. For the SH-2A and for the `sh-elf` ABI, the
tests use the GNU SuperH simulator `sh-elf-run`, which is part of the GDB
source. The simulator also runs the SH-2, SH-3 and SH-4 programs in the
two byte orders. Install
`gcc-sh-elf`, `libnewlib-sh-elf-dev` and `binutils-sh-elf`, build the
simulator (refer to the workflow), then:

```sh
CLANG=build/bin/clang GCC=sh-elf-gcc GCCFLAGS=-m2a LDFLAGS= \
  QEMU=sh-elf-run SYSROOT=/usr/sh-elf TRIPLE=sheb-unknown-elf \
  CFLAGS="-fno-pic -m2a -isystem /usr/sh-elf/include" \
  llvm/utils/clang-retro/superh-qemu/run.sh
```

For the SH-5, `build-tools.sh` builds GNU binutils 2.30, GCC 6.5 and the
SH-5 simulator of GDB 8.1.1. These are the last releases with the SH-5.
The script corrects a defect of the simulator: it converted the
single-precision FPU registers between `float` and `double`. It also
corrects the SHmedia constants of GCC 6.5. Then `run.sh` runs the ABI
test. `MODE=media` runs the same test with SHmedia code. It also runs
`fp.c`, which prints the results of floating-point arithmetic,
conversions and compares, and `div.c`, which prints 32-bit and 64-bit
quotients and remainders. GCC builds the reference with `-mdiv=fp` and
the compiler-rt division routines (with no FPU, `-mdiv=call`); clang builds its own copy of the
routines. `MODE=mixed` links an SHmedia caller with an SHcompact callee,
and the reverse, and runs `ptr-main.c` and `ptr-lib.c` (direct calls and
calls through pointers) with one file in each mode. `MODE=nofpu` runs
the ABI test, `fp.c` and `div.c` with `-m5-32media-nofpu`. The programs
link the compiler-rt soft-float routines, `sqrt.c` (an exact square root
for `fp.c`) and `superh/shmedia_divsi3.S`, which GCC and clang each build:

```sh
llvm/utils/clang-retro/superh-sh5/build-tools.sh $HOME/sh5-tools
CLANG=build/bin/clang TOOLS=$HOME/sh5-tools \
  llvm/utils/clang-retro/superh-sh5/run.sh
CLANG=build/bin/clang TOOLS=$HOME/sh5-tools MODE=media \
  llvm/utils/clang-retro/superh-sh5/run.sh
CLANG=build/bin/clang TOOLS=$HOME/sh5-tools MODE=mixed \
  llvm/utils/clang-retro/superh-sh5/run.sh
CLANG=build/bin/clang TOOLS=$HOME/sh5-tools MODE=nofpu \
  llvm/utils/clang-retro/superh-sh5/run.sh
```

The `clang-retro SuperH tests` workflow runs all these tests.
