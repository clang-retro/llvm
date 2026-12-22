# IA-64 while loops

A while loop does not know its trip count before it starts. Examples are
`strlen`, a search for a key, and a walk along a list. The IA-64 backend
pipelines these loops with `br.wtop`, rotating predicates and control
speculation. This page tells how. Refer to
[IA-64 code generation](ia64-codegen.md) for counted loops.

## Conditions

The MachinePipeliner pass sends a single-block loop that ends with
`br.cond` to itself to the target. The target accepts the loop if:

- The loop condition is a compare in the loop, or a compare and up to
  three parallel compares (`cmp.and`, `cmp.or`) to the same predicate.
  Only the branch reads the condition. The code after the loop can read
  the result of the first compare: the target computes it again after
  the loop.
- The schedule puts the compare in the last stage. Thus, when a check
  finds a NaT, no earlier iteration has a stage that is not complete.
- The stages before the last one (the speculative stages) have no store,
  no call, no instruction with side effects, and no instruction that can
  cause an FP exception. Each load has a speculative form (`ld1.s` to
  `ld8.s`, `ldfs.s`, `ldfd.s`, also with post-increment), and is not
  volatile or atomic.
- A speculative stage after the first one does not write a value for the
  next iteration. This stage also runs before the first iteration
  starts, with values that are not correct.
- No FP value goes to the next iteration.
- The code after the loop can read a general register PHI of the loop. It
  gets the value of the PHI in the last iteration.
- The loop does not use `ar.ec` and has no call or inline assembly.

`-mllvm -ia64-pipeline-while-loops=false` disables these loops.

## The kernel

The last stage is `L` (the number of stages minus one).

- Stages `0` to `L - 1` have no qualifying predicate. Their loads become
  `ld.s`. These stages run for iterations that the loop condition does
  not yet permit.
- Stage `L` runs under `p(16+L)`. The compare writes `p(15+L)`. The
  parallel compares of the loop condition also write `p(15+L)`. A stop
  comes between the compare and the parallel compares.
- `br.wtop` closes the loop. It branches on `p(15+L)`. When the predicate
  is 1, it rotates the registers. When the predicate is 0 and `ar.ec` is
  more than 1, it decreases `ar.ec`, rotates the registers and branches.
  Else the loop ends.
- Before the loop, `mov pr.rot = 0x10000` sets `p16` and `ar.ec = L`. In
  the first `L - 1` iterations, `p(15+L)` is 0, so `br.wtop` decreases
  `ar.ec` to 1. When the compare writes 0, `ar.ec` is 1 and the loop
  ends after the last stage of the last iteration.

Example: a search for a key, with 3 stages and one cycle for each
iteration:

```
        mov ar.ec = r10         // r10 = 2
        mov pr.rot = 0x10000
.LBB0_2:
        (p18) chk.s.m r33, .LBB0_6
        (p18) cmp.ne p17, p0 = r33, r9
        ld8.s r32 = [r8]
        adds r8 = 8, r8
        (p17) br.wtop.sptk .LBB0_2
```

The load writes the rotating register `r32`. `br.wtop` renames it, so
the compare of the next iteration reads it as `r33`.

## Search loops

A search loop has two exits. For example, `strchr` stops at the key and
at the end of the string. The loop has two blocks, and the pipeliner
accepts only a loop with one block. The IR pass `ia64-loop-exit-merge`
makes the two blocks one block before instruction selection.

- The pass examines innermost loops with two blocks: a header and a
  latch that both exit.
- If the latch has no instruction that can fault or has side effects,
  the pass moves the latch into the header.
- Else, if the header has no such instruction, the pass runs the header
  once before the loop. Then the latch comes first in the iteration, and
  the pass moves the header into it. This is the usual shape after loop
  rotation: the latch loads the value that the header tests.
- The new block exits if one of the two exit conditions is true:
  `or i1 %e1, freeze(%e2)`. A new block after the loop then goes to the
  first exit if `%e1` is true, else to the second exit. With one exit
  block, `select` gives the values of its PHIs.
- The moved block runs in the iteration that leaves through the first
  exit. Its instructions do not fault, and the pass removes their poison
  flags.
- The pass moves at most 8 instructions.
- A load can move only if it cannot fault. A loop that loads in both
  blocks (`strcmp`) uses a valid address of the other block, see
  [Loops that load in both blocks](#loops-that-load-in-both-blocks).

The backend makes the `or` a compare and a parallel compare. Example
(`strchr`, 4 stages):

```
.LBB0_5:
        (p19) chk.s.m r33, .LBB0_10
        (p19) chk.s.m r37, .LBB0_10
        (p19) cmp.ne p18, p0 = r3, r33
        ld1.s r35 = [r8]
        adds r8 = 1, r8
        sxt1 r32 = r36
        ;;
        (p19) cmp.ne.and p18, p0 = 0, r37
        (p18) br.wtop.sptk .LBB0_5
```

The kernel is two instruction groups: one element each 2 cycles.

### Loops that load in both blocks

The `strcmp` loop loads `b[i]` in the header and `a[i+1]` in the latch.
A load in the moved block can fault if it runs in the iteration that
leaves through the first exit. Thus the pass changes its address:

```
v = load p        becomes        q = select e1, safe, p
                                 v = load q
```

- `safe` is the address of the load of the other block that reads the
  most bytes. That block runs in each iteration, so `safe` is a valid
  address. The moved load must read the same number of bytes or fewer.
- When `e1` is true, the loop leaves, and the code does not use `v`.
- The load loses its type-based alias information, because it can read
  other memory.
- If the header loads and the latch also loads, the pass runs the header
  once before the loop and moves the header into the latch. Then the
  address of the moved load does not depend on a value of the iteration
  before.

The `select` reads the compare of an earlier stage. A predicate value
that a later stage reads goes to rotating predicates after the stage
predicates. Only the predicated form of a compare can write a rotating
predicate: a compare in a speculative stage gets `(p0)`. A compare writes
0 if a source is NaT, and `chk.s` cannot check a predicate. Thus the
pipeliner accepts such a compare only if stage L checks its sources.

### Loops that skip characters

A loop that skips some characters, such as spaces and tabs, exits in a
`switch`. Its latch only goes back to the header:

```
header: c = load p; switch c, end [' ', latch; '\t', latch]
latch:  p2 = p + 1; br header
```

- If all of the cases go to one block, and the switch has 4 cases or
  fewer, the pass changes the switch to a compare for each case and an
  `or`.
- If the latch only goes back to the header, and it has no instruction
  that can fault or has side effects, the pass moves the latch into the
  header. The loop then has one block and one exit.

The loop condition is then an `or` of compares. `br.wtop` puts 0 in
`p16`, so the target `p(15+L)` of the loop condition is 0 when the
compares run. Thus the first compare is also a parallel compare
(`cmp.eq.or`), and all of the compares go in one instruction group:

```
.LBB0_2:
        (p17) chk.s.m r33, .LBB0_6
        (p17) cmp.eq.or p16, p0 = 32, r33
        ld1.s r32 = [r9], 1
        (p17) cmp.eq.or p16, p0 = 9, r33
        (p16) br.wtop.sptk .LBB0_2
```

The kernel is one instruction group: one element each cycle.

`-mllvm -ia64-loop-exit-merge=false` disables the pass.
`-mllvm -ia64-loop-exit-merge-max=N` sets the maximum number of
instructions to move.
`-mllvm -ia64-loop-exit-merge-max-cases=N` sets the maximum number of
cases of a switch to change.

## Speculation and recovery

An `ld.s` that cannot complete without a fault writes NaT. Linux defers
all faults of `ld.s`, also a page fault on a valid page. Thus the
recovery code is necessary for correct results, and it can run often.

- A speculative value can be NaT if it comes from an `ld.s`, or from a
  value that can be NaT. If stage `L` or the code after the loop reads
  such a value, `(p16+L) chk.s` checks it at the top of the kernel.
- If the value is NaT, the recovery block runs that iteration again with
  the plain body and plain loads. Then it starts the kernel again from
  the next iteration, or goes to the exit.
- The recovery block must know the values at the start of that
  iteration. A value of stage `L` is in the register. A value of stage 0
  is `L` iterations later. If stage 0 adds a constant to the value (an
  `adds` or a post-increment address), an `adds` gives the older value.
  Else a chain of PHIs keeps the older values.
- The values after the loop use the same method.

The blocks:

```
preheader: save pr
init:      PHIs (from the preheader and recovery), ar.ec, pr.rot
top:       PHIs; (p16+L) chk.s v, recovery
body:      stages 0 to L-1, (p16+L) stage L, (p15+L) br.wtop top
kexit:     FP results, clrrrb
merge:     PHIs (from kexit and recovery), restore pr
recovery:  clrrrb, the body, br.cond init, br merge
```

## Tests

Ski does not defer a fault to NaT on a valid page, and Ski does not
deliver signals. Thus a Ski test cannot make the kernel find a NaT for an
iteration that exists. The test option
`-mllvm -ia64-while-recovery-test` adds a check of a value that is always
NaT (`ld8.s` from address 0). Then the recovery code runs for each
iteration, and a Ski test can compare its results with the plain loop.

## Limits

- A value that a later iteration reads is in a rotating general
  register (see [IA-64 code generation](ia64-codegen.md)). A loop value
  stays in a virtual register, because the recovery code reads it. A walk
  along a list keeps the pointer in a loop value, so it is not faster
  than the plain loop.
- A rotating general register can hold NaT after the loop. After
  `br.ret`, the rotating area is in the output registers of the caller,
  and a varargs callee can store them with `st8`, which causes a NaT
  consumption fault. Thus the epilogue of a function with such a loop
  writes 0 to each rotating general register.
- A loop condition that is an "and" of compares (`strchr`) needs two
  instruction groups: the compare, then the parallel compares. An "or"
  of compares needs one group. One group for an "and" needs one more
  instruction, which sets the target before the compares. The usual
  kernels use all 6 issue slots of a cycle, so this does not make them
  faster.
- If a general register value of a speculative stage is NaT and the
  register allocator spills it with `st8`, the store causes a NaT
  consumption fault. Kernels are small, so the allocator usually does
  not spill in them.
