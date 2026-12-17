# DEC Alpha code generator

This page tells about the code generator of the Alpha back end (step A3).
For the target, the assembler and the object files, refer to
[DEC Alpha](alpha.md).

## Use

```sh
llc -mtriple=alpha-pc-windows-gnu prog.ll -o prog.s
llc -mtriple=alpha-pc-windows-gnu -filetype=obj prog.ll -o prog.obj
```

The default CPU is `generic` (an EV4 without extensions). All Windows NT
Alpha systems can run this code. Use `-mcpu=ev56` or `-mattr=+bwx` for the
byte and word instructions.

The code generator writes only COFF objects and assembly for Windows
triples.

## Registers and values

The registers are 64 bits. The code generator keeps the `i32` and the
`i64` values in the integer registers, and the `f32` and the `f64` values
in the floating-point registers.

An `i32` value is always sign-extended to 64 bits. The Alpha calling
standard sets this rule, also for unsigned values. Thus:

- The 32-bit instructions `addl`, `subl`, `mull` and `ldl` make the `i32`
  results.
- The 64-bit compares (`cmpeq`, `cmplt`, `cmpult` and the others) give the
  correct result for `i32` operands, signed and unsigned.
- A sign extension from `i32` to `i64` needs no instruction. A zero
  extension is `zapnot x, 15`. A truncation is `addl zero, x` (`sextl`).
- A logical right shift of an `i32` value clears the high 32 bits first.

The code generator uses these registers for special tasks:

| Register | Task |
| --- | --- |
| `fp` (r15) | The frame pointer, when the function needs one |
| `ra` (r26) | The return address |
| `t12` (r27) | The address of the callee of an indirect call |
| `at` (r28) | The scratch register for large frame offsets. It is reserved. |
| `gp` (r29) | Not used by Windows NT. It is reserved. |
| `sp` (r30) | The stack pointer |

## Calling convention

| Item | Rule |
| --- | --- |
| Arguments 1 to 6 | Argument N goes in `a0`+N if it is an integer, or in `f16`+N if it is a floating-point value. The register with the same number in the other register file is not used. |
| Other arguments | 8-byte stack slots at `0(sp)`, `8(sp)`, and up, in the frame of the caller |
| Integer result | `v0` |
| Floating-point result | `f0`, and `f1` for the second part |
| Callee-saved registers | `s0` to `s5`, `fp`, `ra`, `f2` to `f9` |
| Stack alignment | 16 bytes |

A direct call is `bsr ra, func`, with an `IMAGE_REL_ALPHA_BRADDR`
relocation. The range of `bsr` is +/-4 MB. An indirect call loads the
address in `t12`, then does `jsr ra, (t12)`. Windows NT does not use a
global pointer, so the code generator does not set `gp`.

## Stack frame

From the top of the frame to `sp`:

1. The stack arguments of the caller (above the frame).
2. The save slots of the callee-saved registers.
3. The local variables and the spill slots.
4. The outgoing stack arguments (at `sp`).

The prologue does `lda sp, -size(sp)`, then saves the callee-saved
registers with `stq` and `stt` relative to `sp`. A function with a
variable-sized object (`alloca` with a variable size) sets `fp` to `sp`
after the saves (`bis sp, sp, fp`). The epilogue sets `sp` from `fp`,
restores the registers, then releases the frame.

A frame of 32 KB or more is allocated in two steps. The first step moves
`sp` by the size of the save area. Then the prologue saves the registers.
The second step (`ldah` and `lda`) moves `sp` by the remainder. Thus each
save has a 16-bit displacement from `sp`, as the Windows NT unwinder
requires. The epilogue does the steps in the opposite order.

Windows NT commits the stack one page (8 KB) at a time, through a guard
page. Thus a frame that is larger than one page touches each page before
the prologue moves `sp`. For each page, the prologue does
`lda at, -8192(base)` and `stq zero, 0(at)`, from the top page down. The
base is `sp` for the first page and `at` for the next pages. The unwinder
does not read these instructions, because their base register is not
`sp`.

`stacksave` and `stackrestore` (for example, the scope of a C
variable-length array) copy `sp` to a register and back.

## Function tables

Each function gets an entry in `.pdata` for the Windows NT unwinder. The
entry has five 32-bit words: the start address, the end address, the
exception handler (0), the handler data (0) and the address after the
prologue. Each address has an `IMAGE_REL_ALPHA_REFLONG` relocation. The
prologue ends after the saves of the callee-saved registers and the
`bis sp, sp, fp`. The code is shared with MIPS and PowerPC
(`llvm/lib/CodeGen/AsmPrinter/WinFunctionTable.cpp`). lld sorts the
entries (see [DEC Alpha in lld](alpha-lld.md)).

An offset of 32 KB or more from `sp` or `fp` uses `ldah at, hi(sp)`, then
`lo(at)` in the memory instruction.

## Addresses and constants

The address of a symbol is two instructions:

```asm
        ldah    t0, %hi(sym)(zero)
        lda     t0, %lo(sym)(t0)
```

A load or a store puts the `%lo` part in its displacement:
`ldl v0, %lo(sym)(t0)`.

A constant is the zero register, one `lda`, or `ldah` and `lda`. A
constant that does not fit in 32 bits makes its high 32 bits, shifts them
left by 32 with `sll`, then adds the low 32 bits.

## Byte and word access

The EV4 and the EV5 have no byte or word load and store. Without BWX, the
code generator uses these sequences:

| Access | Sequence |
| --- | --- |
| Load a byte | `ldq_u q, 0(p)`, then `extbl q, p, v` |
| Load an aligned word | `ldq_u q, 0(p)`, then `extwl q, p, v` |
| Store a byte | `insbl v, p, i`, `ldq_u q, 0(p)`, `mskbl q, p, q`, `bis q, i, q`, `stq_u q, 0(p)` |
| Store an aligned word | The same, with `inswl` and `mskwl` |

A word that is not 2-byte aligned becomes two byte accesses. A store of a
byte or a word loads and stores the full quadword. Thus two threads that
write to different bytes of the same quadword can lose a write. Code that
must prevent this needs BWX (`-mcpu=ev56` or later).

With BWX, the code generator uses `ldbu`, `ldwu`, `stb`, `stw`, `sextb` and
`sextw`.

## Run-time helpers

The Alpha has no divide instruction. A division or a remainder calls a
compiler-rt helper with the standard calling convention: `__divsi3`,
`__udivsi3`, `__modsi3`, `__umodsi3`, `__divdi3`, `__udivdi3`, `__moddi3`
and `__umoddi3`. The Microsoft run-time library for Alpha has other helpers
with a special calling convention. The code generator does not use them.

## Thread-local variables

Thread-local variables use emulated TLS. The address of a variable comes
from `__emutls_get_address` (in the compiler-rt builtins), with the control
variable `__emutls_v.NAME`. The Windows NT targets before 6.0 use emulated
TLS by default. There is no native TLS model (`_tls_index` and the TLS
directory) yet. Without `-femulated-tls`, a thread-local variable is a
fatal error.

## Floating point

The registers hold an `f32` value in the T format (64 bits). Thus the T
and the S instructions use the same registers, and `fpext` from `f32` to
`f64` needs no instruction. `lds` and `sts` convert between the S format in
memory and the T format.

| Operation | Instructions |
| --- | --- |
| `fadd`, `fsub`, `fmul`, `fdiv` | `addt`, `subt`, `mult`, `divt` (`f64`) and the S forms (`f32`) |
| `fneg`, `fabs`, `copysign` | `cpysn`, `cpys f31`, `cpys` |
| `fptrunc` | `cvtts` |
| `+0.0` | `f31` |
| Other constants | A load from the constant pool |
| `sqrt` | `sqrtt/su` or `sqrts/su` with FIX, else a call to `sqrt` |

A compare (`cmpteq/su`, `cmptlt/su`, `cmptle/su`, `cmptun/su`) writes 2.0
for true and 0.0 for false to a floating-point register. The `/su` forms do
not trap on a NaN. Then:

- A branch uses `fbne` or `fbeq` on the result.
- A select of floating-point values uses `fcmovne` or `fcmoveq`.
- An integer result moves the compare result to an integer register.

The conversions:

| Conversion | Instructions |
| --- | --- |
| Signed integer to `f64` or `f32` | Move the integer to a floating-point register, then `cvtqt` or `cvtqs` |
| `f64` or `f32` to a signed integer | `cvttq/c` (round toward zero), then move the result to an integer register |
| Unsigned `i32` | Zero-extend to `i64`, then use the signed conversion |
| Unsigned `i64` | The generic sequences of LLVM |

A move between the register files uses `itoft` and `ftoit` on CPUs with
FIX (`-mcpu=ev6` or later). On the other CPUs, it stores the value to a
stack slot and loads it into the other register file.

## Variable arguments

A function with variable arguments saves the argument registers of the
unnamed arguments in its prologue:

| Area | Address |
| --- | --- |
| Stack arguments | `base + 48` and up |
| `a0` to `a5` | `base` to `base + 47` |
| `f16` to `f21` | `base - 48` to `base - 1` |

`va_list` is the structure `{ char *base; int offset; }`. `va_start` sets
`base` to the save area of `a0` to `a5`, and `offset` to the size of the
named arguments. An argument at `offset` is at `base + offset`. A
floating-point argument with an offset below 48 is at
`base + offset - 48`. `va_copy` copies the structure.

A call to a function with variable arguments uses the usual calling
convention.

## Atomic operations

An atomic load or store is an ordinary load or store. `MB` goes before
and after each atomic operation that needs ordering, and a fence is `MB`.

A compare-and-swap of a longword or a quadword is a loop:

```asm
loop:   ldl_l   v0, 0(a0)       # ldq_l for a quadword
        cmpeq   v0, a1, at
        beq     at, done
        bis     a2, a2, at
        stl_c   at, 0(a0)       # stq_c for a quadword
        beq     at, loop
done:
```

The pass `AlphaExpandAtomicPseudo` makes the loop after register
allocation. Thus no spill or reload goes between `ldl_l` and `stl_c`. A
store there can clear the lock flag. The loop uses `at` as a scratch
register.

The other read-modify-write operations (`atomicrmw`) are compare-and-swap
loops that AtomicExpand makes. Without BWX, a byte or word operation
works on the longword that holds it: a load reads the longword and shifts
it, and a store is a compare-and-swap of the longword. With BWX, `ldbu`,
`ldwu`, `stb` and `stw` do byte and word loads and stores.

## Inline assembly

| Constraint | Meaning |
| --- | --- |
| `r` | An integer register |
| `f` | A floating-point register |
| `{$N}`, `{$fN}` | The integer or floating-point register N |

Clang changes the software names (`v0`, `a0`, `sp`) to `$N`. Thus a
variable such as `register void *p __asm__("v0")` works. A clobber list
can name the registers in the same way.

## Scheduling

`AlphaSchedule.td` has a scheduling model for each processor family. The
`-mcpu` option selects the model:

| Model | CPUs | Issue | Order | Load | Integer multiply | FP add and multiply |
| --- | --- | --- | --- | --- | --- | --- |
| `EV4Model` | `generic`, `ev4`, `ev45` | 2 | In order | 3 | 21 to 23 (not pipelined) | 6 |
| `EV5Model` | `ev5`, `ev56`, `pca56` | 4 | In order | 2 | 8 to 14 | 4 |
| `EV6Model` | `ev6`, `ev67` | 4 | Out of order | 3 | 7 | 4 |

The latencies are in clocks, for a hit in the first-level cache. The
floating-point divider and the square root are not pipelined. One
multiclass (`AlphaSchedRW`) gives the instruction classes of all the
models. The models are not complete: an instruction without a class has a
latency of one clock.

The machine scheduler runs for all the models. The post-RA scheduler runs
for EV4 and EV5, which issue in order. The schedulers do not move
instructions across the instructions of the prologue and the epilogue
(`AlphaInstrInfo::isSchedulingBoundary`), so the prologue keeps the shape
that the Windows NT unwinder reads.

## Limits

These items are not complete:

- Branch relaxation for conditional branches farther than 4 MB.
- Stack probes for variable-sized objects. A variable-sized object that is
  larger than one page (8 KB) can skip the guard page.
- CodeView debug information. A COFF object gets the compiler information
  with the CPU type Alpha (0x30), but no line or type records.
