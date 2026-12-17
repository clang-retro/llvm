# IA-64 while loops

A while loop does not know its trip count before it starts. Examples are
`strlen`, a search for a key, and a walk along a list. The IA-64 backend
pipelines these loops with `br.wtop`, rotating predicates and control
speculation. This page tells how. Refer to
[IA-64 code generation](ia64-codegen.md) for counted loops.

## Conditions

The MachinePipeliner pass sends a single-block loop that ends with
`br.cond` to itself to the target. The target accepts the loop if:

- The loop condition is a compare in the loop, and only the branch reads
  it.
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
- The loop does not use `ar.ec` and has no call or inline assembly.

`-mllvm -ia64-pipeline-while-loops=false` disables these loops.

## The kernel

The last stage is `L` (the number of stages minus one).

- Stages `0` to `L - 1` have no qualifying predicate. Their loads become
  `ld.s`. These stages run for iterations that the loop condition does
  not yet permit.
- Stage `L` runs under `p(16+L)`. The compare writes `p(15+L)`.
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
        mov ar.ec = r9          // r9 = 2
        mov pr.rot = 0x10000
.LBB1_2:
        (p18) chk.s.m r9, .LBB1_6
        (p18) cmp.ne p17, p0 = r9, r33
        ld8.s r9 = [r8]
        adds r8 = 8, r8
        (p17) br.wtop.sptk .LBB1_2
```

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

- A general register value of the kernel must not live longer than the
  initiation interval, as in counted loops. A walk along a list keeps the
  pointer for the next iteration and for the compare, so a copy can make
  the kernel two cycles long. This loop is not faster than the plain
  loop.
- If a general register value of a speculative stage is NaT and the
  register allocator spills it with `st8`, the store causes a NaT
  consumption fault. Kernels are small, so the allocator usually does
  not spill in them.
