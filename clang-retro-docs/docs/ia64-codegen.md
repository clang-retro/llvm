# IA-64 code generation

This page tells how the IA-64 backend makes code: instruction groups,
bundles, scheduling, loops, and the optimizations that use the features of
the architecture. Refer to [IA-64 (Itanium)](ia64.md) for the use of the
backend.

## Instruction groups

The `IA64Bundling` pass puts stops between instructions that have a
read-after-write or a write-after-write dependency. The pass uses the
exceptions that the architecture permits in one instruction group:

- An integer compare, then a branch on the predicate that it writes.
- A move to a branch register, then a branch or a return through that
  register.
- A move to `ar.pfs`, then `br.ret`.

The exception for a compare applies only to a branch unit instruction.
`chk.s` is not one, and `mov pr = r` and `mov pr.rot` are not compares.
`mov r = pr` reads all the predicates and `mov pr = r` writes all of
them, so the pass also finds these dependencies.

Debug values and other meta instructions make no code, so they do not
add stops. Thus `-g` does not change the instructions or the stops.

Pending writes go from a block to the next block only on the fall-through
path. If the block before cannot fall through, the pass starts with no
pending writes. A taken branch ends a group. So when a write from the
block before conflicts with an instruction in a block that a branch goes
to (such as a loop header), the stop goes at the top of the block. There
the stop costs nothing on the paths that come in through a branch, such
as each iteration of a loop.

The `.explicit` check of the integrated assembler and the GNU `as`
`-xexplicit` check find no violations in the compiler output. Refer to
[IA-64 dependency checks](ia64-dependency-checks.md).

## Bundle order

The object streamer puts the instructions into bundles in their order. An
instruction that does not fit the next slot of a template makes nops. At
`-O1` and higher, the `IA64BundleOrder` pass runs after `IA64Bundling`. It
can change the order of the instructions in an instruction group, so that
the streamer makes fewer bundles.

- The pass counts bundles with the same packer as the streamer
  (`IA64Bundle.h`). The unit of each opcode comes from the encoder
  (`IA64::getSlotNeed`).
- Two instructions keep their order if one writes a register that the
  other uses, or if both access memory and one is a store.
- Branches, calls, instructions with side effects, and the prologue and
  epilogue instructions keep their position.
- The pass does not change a group with inline assembly, a label or an
  instruction that the encoder does not know. A debug value moves with
  the instruction before it.
- For a group of five or fewer instructions, the pass tries all the
  permitted orders. For a larger group, it uses a greedy search. The
  number of bundles never increases.
- `-mllvm -ia64-bundle-order=false` disables the pass.

The stops do not change, so the number of instruction groups does not
change. On 80 libm files, the pass removes 3.3% of the bundles. On the
string functions, it removes 1.2%.

## Scheduling

`IA64Schedule.td` has the scheduling model of the Itanium 2 processor. The
units and the latencies come from the public *Intel Itanium 2 Processor
Reference Manual for Software Development and Optimization* (tables 2-1 and
4-3). The `generic` CPU and the `itanium2` CPU use this model.

- Six instructions issue in one cycle: four M ports (M0 and M1 for loads,
  M2 and M3 for stores), two I ports, two F ports and three B ports.
- Latencies: ALU 1, integer load 1 (L1D hit), FP load 6 (L2 hit), fma 4,
  getf 5, setf 6, multimedia 3 (to an ALU consumer).
- The machine scheduler runs before and after register allocation. The
  prologue and epilogue instructions are scheduling boundaries, so that
  their unwind directives stay correct.
- The instructions have no side effects unless they need them (`alloc`,
  `mf`, moves to `ar.pfs` and `ar.ccv`, moves of all the predicates,
  `cmpxchg`, branches). Loads set `mayLoad`, so they are not barriers to
  each other.
- Each load and store keeps its memory operand from instruction selection.
  The schedulers use alias analysis (`useAA`), so a load can go above a
  store to different memory. The software pipeliner also needs the memory
  operands: without them, it does not change a loop with loads or stores.

## Region scheduling

The machine scheduler works on one block at a time. A block that ends
with a conditional branch often has free slots. The `IA64RegionSchedule`
pass moves instructions of a successor up into these slots, before
register allocation.

- The successor must have only this block as its predecessor, and it must
  be in the same loop. The pass examines the most probable successor
  first.
- An instruction moves only if it is safe on the other path: no memory
  access, no side effects, not a copy, and only virtual registers as
  results.
- Each register that the instruction reads must be ready in the block: a
  value from the block, from a block before it, from an instruction that
  moved already, or a constant register (`r0`).
- The block must have a free slot (six instructions each cycle), and the
  instruction must be able to start before the block ends. Not more than
  8 instructions move from one successor.
- `-mllvm -ia64-region-sched=false` disables the pass.

### Control speculation

The pass also moves FP loads of the successor up into the block, as
speculative advanced loads (`ldfd.sa`, `ldfs.sa`). A check load
(`ldfd.c.clr`) stays where the load was.

- A fault of `ld.sa` is deferred: the load writes NaTVal and makes no ALAT
  entry. The check load then loads again, and the fault occurs only on the
  path that needs the value.
- A store between the two loads that writes the same address removes the
  ALAT entry. Thus the check load also loads again.
- Only the load moves. The instructions that use the value stay after the
  check load.
- A load moves only if no store, call or instruction with side effects
  comes before it in the successor. Not more than 8 loads in one block.
- Only FP loads move. An FP spill (`stf.spill`) keeps NaTVal, but an
  integer spill (`st8`) of a NaT register causes a fault.
- `IA64CheckLoadFixup` finds the `ld.sa` in the block before the check
  (through blocks that have one predecessor). If the register allocator
  changed the register between the two loads, the check becomes a plain
  load.
- `-mllvm -ia64-control-spec=false` disables control speculation.

`IA64IntControlSpec` does the same for integer loads, after register
allocation (thus no NaT value is spilled with `st8`). It is off by default.
`-mllvm -ia64-int-control-spec` turns it on.

- It moves up to 4 loads from the top of the likely successor into the
  block with the branch, as `ld8.sa` (and `ld1.sa`, `ld2.sa`, `ld4.sa`).
  The successor must have one predecessor. A load moves only if no store,
  call or instruction with side effects comes before it.
- The register of the load must be dead at the end of the block and on
  the other path. If it is not free, the pass uses a free scratch register
  (r2, r3, r8-r11, r14-r31) and changes the uses to that register.
- On Itanium 2 an integer load that hits the first-level cache takes 1
  cycle, and the use of the check load must be in a later instruction
  group. Thus the move gives no cycles on a cache hit, and it uses one more
  M slot. It can help when the load misses the cache. Measure it on
  hardware before you turn it on.

## Counted loops

The HardwareLoops pass changes an innermost loop with a known iteration
count into a counted loop. The loop count goes into `ar.lc` (the count
minus one) before the loop, and `br.cloop` closes the loop. Thus the loop
needs no compare and no add for its exit test.

- `IA64TTIImpl::isHardwareLoopProfitable` selects the loops. A loop with
  inline assembly or a call to a function that returns twice (`setjmp`)
  does not change.
- `ar.lc` is preserved across calls. A function that writes `ar.lc` copies
  it at its entry and writes it back before each return
  (`IA64SaveLoopCount`).
- `br.cloop` is only allowed in slot 2 of a bundle. The object streamer
  puts it there.
- The unwind information does not record the copy of `ar.lc`.

## Software pipelining

At `-O1` and higher, the MachinePipeliner pass runs on the counted loops.
It puts the work of more than one iteration in the loop body (the
kernel). It also runs on while loops, which use `br.wtop` and speculative
loads: refer to [IA-64 while loops](ia64-while-loops.md).

### Kernel-only loops with rotating registers

The target first tries a kernel-only loop. This loop has no prologue and
no epilogue. The rotating registers do the work of the prologue and the
epilogue (`IA64RotatingExpander`).

- Each instruction gets a qualifying predicate from `p16` to `p63`. Stage
  `s` uses `p(16+s)`.
- Before the loop, the code sets `ar.lc` to the count minus one, and
  `ar.ec` to the number of stages. `mov pr.rot = 0x10000` sets `p16` and
  clears `p17` to `p63`.
- `br.ctop` closes the loop. Each time, it rotates `f32` to `f127` and
  `p16` to `p63` by one register. While `ar.lc` is not zero, it sets `p63`
  (the new `p16`). Then it clears `p63` until `ar.ec` is one. Thus the
  loop runs for the count plus the number of stages minus one.
- An FP value gets a rotating register. A use that is `d` iterations
  later reads the register `d` above it. The FP registers must not be
  more than 96.
- A general register value that a later iteration reads gets a rotating
  general register `r(32+R)`, as an FP value. A use `d` iterations later
  reads `r(32+R+d)`. The rotating area starts at `r32`, and its size is a
  multiple of 8: `alloc r = ar.pfs, 0, l, o, sor`. The area is reserved in
  all of the function, and the incoming arguments go to other registers
  before the loop. The area of the function is the largest area of its
  loops. Each `br.ctop`, `br.wtop` and `clrrrb` renames all of this area,
  also in a loop that uses fewer rotating registers. A loop can use up to 48 rotating general registers.
- A loop value (the result of a PHI) and a value that no later iteration
  reads stay in virtual registers. A use in the next iteration of a loop
  value reads a PHI.
- `-mllvm -ia64-rotating-grs=false` keeps all general register values in
  virtual registers. Then a value that a later iteration reads goes
  through a chain of PHIs, and the register allocator can add copies.
- After the loop, `clrrrb` sets the rotation base to zero.
- `p16` to `p63` are preserved across calls. The code copies `pr` before
  the loop and restores these predicates after the loop with
  `mov pr = r, 0x10000`. `ar.ec` needs no copy, because `br.call` and
  `br.ret` keep it in `ar.pfs`.
- `p16` to `p63` are always reserved. `f32` to `f127` are reserved only
  in a function that has a loop with rotating registers.
- A kernel-only loop can have up to 24 stages. Other loops can have only
  3 stages.
- `-mllvm -ia64-rotating-regs=false` disables kernel-only loops.

### Loops with a prologue and an epilogue

If the target cannot make a kernel-only loop, the pipeliner adds a
prologue and an epilogue.

- Each prologue tests the count with `br.cloop` to the next block, and
  then goes to the epilogue with a plain branch. `br.cexit` is not used,
  because it also rotates the registers and changes `ar.ec`.
- The target uses the schedule only if no value lives longer than the
  initiation interval.

### Latency and memory order

- The pipeliner uses the scheduling model. A DAG mutation
  (`IA64LoopCarriedLatency`) gives a value that goes to the next
  iteration the latency of the operand that writes it. Thus the
  recurrence of an `fma` accumulator is 4 cycles, and the recurrence of a
  post-increment address is 1 cycle.
- A post-increment store can share its address register with a load.
  Then the store must wait for the load. The `IA64SplitStoreAddress` pass
  gives the store its own address register. Thus `y[i] = a*x[i] + y[i]`
  with `restrict` pointers runs at one element each cycle.
- IA-64 has no register + offset address, so `a[i - 1]` uses
  `adds r = -1, r`. Before register allocation, the target gives the
  pipeliner the base and offset through this `adds`. Thus the pipeliner
  knows that `a[i - 1]` and `a[i]` of two iterations with a step of 2 do
  not overlap.
- A loop with pointers that can alias has a memory recurrence. The next
  section tells how the compiler removes it.
- `-mllvm -ia64-pipeliner=false` disables the pass.

### Loops with pointers that can overlap

In `a[i] = b[i] * 2.0` without `restrict`, the store to `a[i]` can write
the memory of a later `b[i]`. Thus the load of the next iteration cannot
start before the store of this iteration.

At `-O2` and `-O3`, the `IA64LoopVersioningPass` IR pass makes two
versions of such a loop. It runs before the loop vectorizer.

- A run-time check compares the address ranges of the pointers before the
  loop.
- If the ranges do not overlap, the first version runs. Its loads and
  stores have noalias metadata, so the pipeliner can overlap its
  iterations.
- If the ranges overlap, the second version runs. This is the original
  loop.

The pass selects a loop only when all these conditions are true:

- The loop is an innermost loop with one exit and a known iteration
  count.
- The loop has 1 to 4 pointer checks
  (`-mllvm -ia64-loop-versioning-max-checks=N`).
- The loop has 64 or fewer IR instructions
  (`-mllvm -ia64-loop-versioning-max-instrs=N`).
- The function does not have `optsize` or `minsize` (`-Os`, `-Oz`).

For three such loops of 1000 elements, Ski counts 33% fewer cycles. The
pipeliner does not overlap all versioned loops. For example, the byte
loop of `swab` gets a schedule with an initiation interval of 3 and one
stage. Then the check only makes the code larger.

`-mllvm -ia64-loop-versioning=false` disables the pass.
`opt -passes=ia64-loop-versioning` runs the pass alone.

## Post-increment loads and stores

A load or a store can add an increment to its address register after the
access: `ld8 r8 = [r9], 8` and `st8 [r9] = r8, 8`. Then a loop needs no
add for each pointer.

- The DAG combiner makes a POST_INC load or store from a load or store and
  an add of its address in the same block. `getPostIndexedAddressParts`
  accepts an increment from -256 to 255 (9 bits). Volatile and atomic
  accesses do not change.
- `getPreferredAddressingMode` asks loop strength reduction for addresses
  that these forms can use.
- The forms are `LD{1,2,4,8}_POST`, `LDF{4,8}_POST`, `ST{1,2,4,8}_POST`
  and `STF{4,8}_POST`. The new address is a second result, tied to the
  address input. A sign-extending load gets `sxt` after it.

## Prefetch

`lfetch` moves a cache line near the processor. It does not fault, and it
writes no register.

- `llvm.prefetch` (`__builtin_prefetch`) becomes `lfetch`. A write
  prefetch uses `.excl`. The locality 3, 2, 1, 0 gives no hint, `.nt1`,
  `.nt2` and `.nta`. An instruction prefetch is removed.
- The option `-mllvm -ia64-loop-prefetch` adds the loop data prefetch pass.
  This pass adds an `lfetch` for each strided access in a loop. The
  distance is 600 instructions, and the line size is 128 bytes. The option
  is off by default, because Ski does not model the caches. Measure it on
  hardware before you use it.

## If-conversion

Each IA-64 instruction has a qualifying predicate. If-conversion uses it in
place of a branch around a small block.

- TableGen makes a predicated form, `NAME_P`, of 139 instructions: the
  ALU, shift, compare, FP and move instructions, and the loads and
  stores (with the post-increment forms). The form has the operands of `NAME` and a predicate as the last
  operand. A form that writes a register also reads the old value of that
  register, tied to the result. When the predicate is false, the register
  keeps that value.
- The table `IA64PredForms` connects each form to its base instruction.
  The code emitter encodes the base instruction and puts the predicate in
  bits 0-5.
- The early if-predicator (`-ia64-ifcvt`, on by default) runs on the SSA
  form. It predicates a triangle (if) or a diamond (if-else) and removes
  the branch. The "else" block uses the complement predicate. The compare
  gets a second target (`NAME_PAIR`, table `IA64PairForms`): `cmp.lt p6,
  p7 = r8, r9` writes the relation to `p6` and its complement to `p7`.
- The two targets of one compare are mutually exclusive: only one of the
  instructions that they predicate executes. So the stop pass lets these
  instructions write and read the same register in one instruction group.
  GNU `as` finds the same relation from the compare.
- The old value that a predicated form reads is not a read in the
  hardware. The stop pass ignores it, and the schedulers give its
  dependence the latency 0.
- At the merge, a value that a predicated form makes writes the merge
  register directly, with the value of the other path as its old value.
  Otherwise a predicated `mov` selects the value.
- The cost model: Itanium 2 issues six instructions in one cycle. A branch
  costs one cycle, and a misprediction costs six more. The model converts
  a block if the issue cycles of the instructions that do nothing are not
  more than the expected branch cost.
- A loop body that becomes one block can be software pipelined.

## Parallel compares

A condition with `&&` or `||` uses parallel compares. An and-type compare
(`cmp.eq.and`) clears its target if the relation is false. An or-type
compare (`cmp.eq.or`) sets its target if the relation is true. Compares of
one type can write the same predicate in one instruction group. Thus a
condition with many parts takes two groups: the first compare, then all
the other compares.

- A parallel compare can test eq or ne with a register or an 8-bit
  immediate, or a relation of zero and a register (`a < 0`, `a >= 0`).
- Other parts of an or-condition use `(q) cmp.eq.or p = r0, r0`. `q` is
  the normal compare of that part, and it runs in the first group.
- Other parts of an and-condition use the inverse compare `q` and
  `(q) cmp.ne.and p = r0, r0`. The DAG combiner makes these parts
  (`IA64ISD::PCLR`).
- A branch can read the target in the same group as the compares.
- The target keeps `select (or c0, c1), x, y` as one select, and does not
  split a branch on `c0 || c1` into two branches (`setJumpIsExpensive`).
- The stop pass and the scheduler let compares of one type write the same
  target in one group (`ParCmp` in `TSFlags`).

## Branches

- `IA64BranchHints` runs last. It gives each conditional branch the hint
  of the probability that it is taken. The limits are those of GCC:
  less than 2% `.spnt`, less than 50% `.dpnt`, less than 98% `.dptk`,
  else `.sptk`. The probabilities come from profile data, or else from
  the static heuristics of LLVM (`__builtin_expect`, loop back edges,
  cold calls). `-mllvm -ia64-branch-hints=false` makes all branches
  `.sptk`.
- `br.cexit` is `.spnt`, because it is taken only when the count is zero.
- A compare with a constant in -128..127 uses the A8 form
  `cmp.rel p = imm8, r3`. The constant is the first operand, so `a > c`
  is `c < a`, and `a < c` is `!(c - 1 < a)`. Before, each constant went
  into a register first, which also needed a stop before the compare.
- Block placement and branch folding can reverse a branch condition. The
  compares write `p0` for the complement predicate, so `analyzeBranch`
  finds the compare that sets the predicate. If the branch is the only
  reader of the predicate and the relation has a complement (`eq` and
  `ne`, `lt` and `ge`, `fcmp.lt` and `fcmp.nlt`, `ord` and `unord`, and
  the others), the condition has a second part. `insertBranch` then gives
  the compare the complement relation. The FP `n` relations are true when
  the operands are unordered, so the result is correct for NaN.

## Data speculation

The scheduler cannot move a load above a store that can write the same
memory. `IA64DataSpeculation` (`IA64Speculate.cpp`) runs before register
allocation and does this with the ALAT (advanced load address table):

- The load moves above the first store that can alias it, as an advanced
  load (`ldfd.a`). The processor keeps the address in the ALAT. A store to
  the same address removes the entry.
- A check load (`ldfd.c.clr`) stays where the load was. If the ALAT entry
  is still there, the check load keeps the register value. Its latency is
  then 0 (Itanium 2 manual, table 4-1). If not, it loads again, and the
  processor stops for 8 cycles.
- The pass does not move a load above a store to the same address, above
  a call, a fence, inline assembly or an ordered (volatile or atomic)
  access, or above the instruction that computes its address. It moves
  the address computation up with the load if the computation has no side
  effects.
- The check load has the value of the advanced load as a tied input, so
  the register allocator gives both loads the same register.
  `IA64CheckLoadFixup` runs before the stop pass. If the last write of the
  register before a check load is not its advanced load with the same
  address register (for example a copy or a reload), the check load
  becomes a plain load.
- By default only FP loads (latency 6) are speculated. An integer load
  has a latency of 1, so the gain is small and an ALAT miss costs 8 cycles.
  `-mllvm -ia64-data-spec=all` also speculates integer loads, and
  `-mllvm -ia64-data-spec=none` disables the pass.
- Ski always does the load of a check load again, so a Ski test cannot
  find an incorrect ALAT hit. The tied register and `IA64CheckLoadFixup`
  prevent it.

This pass does not move loads in a loop to an earlier iteration. For
loops, refer to
[Loops with pointers that can overlap](#loops-with-pointers-that-can-overlap).
For control speculation, refer to [Control speculation](#control-speculation).

## Multimedia vectors

The 64-bit vector types `v8i8`, `v4i16` and `v2i32` are legal. They use the
general registers (register class `GRV`) and the integer multimedia
instructions.

| Operation | Instructions |
| --- | --- |
| Add, subtract | `padd1/2/4`, `psub1/2/4` |
| Saturating add, subtract | `padd1/2.sss`, `padd1/2.uuu`, `psub1/2.sss`, `psub1/2.uuu` |
| Average (round up) | `pavg1`, `pavg2` |
| Compare | `pcmp1/2/4.eq`, `pcmp1/2/4.gt` |
| Minimum, maximum | `pmin1.u`, `pmax1.u` (`v8i8`), `pmin2`, `pmax2` (`v4i16`) |
| Multiply | `pmpyshr2.u` with a count of 0 (`v4i16`) |
| Shift | `pshl2/4`, `pshr2/4`, `pshr2/4.u` |
| Splat | `mux1 @brcst`, `mux2 0x0`, `mix4.r` |
| And, or, xor, load, store | `and`, `or`, `xor`, `ld8`, `st8` |

- A vector argument or return value goes in a general register as an
  `i64`.
- A compare gives all ones or all zeros in each element. An unsigned
  compare flips the sign bit of the two operands and then uses
  `pcmp.gt`. Other compares swap the operands or invert the result.
- A shift with the same count in all elements uses one instruction. A
  shift with different counts, and all shifts of `v8i8`, are done one
  element at a time.
- A constant vector becomes one 64-bit constant. Other vectors and
  element inserts and extracts use shifts, masks and `or`.
- A vector load or store needs 8-byte alignment. A misaligned vector
  access is done one element at a time.

### Paired singles

The type `v2f32` is legal in the FP registers (register class `FPV`). The
significand holds element 0 in bits 31-0 and element 1 in bits 63-32.

| Operation | Instructions |
| --- | --- |
| Add, subtract | `fpma`, `fpms` with the pair (1.0, 1.0) as multiplier |
| Multiply | `fpmpy` |
| Fused multiply-add | `fpma`, `fpms`, `fpnma` |
| Negate, absolute value, copy sign | `fpneg`, `fpabs`, `fpnegabs`, `fpmerge.s` |
| Compare | `fpcmp.eq`, `.lt`, `.le`, `.unord`, `.neq`, `.nlt`, `.nle`, `.ord` |
| Minimum, maximum | `fpmin`, `fpmax` (`a < b ? a : b` and `a > b ? a : b`) |
| Build, splat | `fpack`, or `setf.sig` for a constant |
| Element extract, insert | `getf.sig`, `setf.s`, `getf.s` |
| Convert to integer | `fpcvt.fx.trunc`, `fpcvt.fxu.trunc` |
| Load, store | `ldf8`, `stf8` |

- A `v2f32` argument or return value goes in an FP register (F8-F15), as
  in gcc (`V2SFmode`). A variadic `v2f32` goes in a general register.
- A compare gives a mask in an FP register. `getf.sig` moves it to a
  general register as a `v2i32`.
- Divide, square root and conversion from integers are done one element
  at a time.

### Vectorizers

The loop vectorizer and the SLP vectorizer do not make these vectors. They
cannot make sure that an access is aligned to 8 bytes, and a misaligned
vector loop is slower than the scalar loop. Use vector extensions
(`__attribute__((vector_size(8)))`) to get the multimedia instructions.
`-mllvm -ia64-autovec` lets the vectorizers use the vectors, for tests.
