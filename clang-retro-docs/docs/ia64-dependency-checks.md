# IA-64 dependency checks

The instructions of one IA-64 instruction group execute as if in
parallel. A stop (`;;`) or a taken branch ends a group. In a group:

- An instruction must not read a resource that an earlier instruction
  writes (RAW).
- Two instructions must not write the same resource (WAW).

The assembler parser (`IA64AsmParser.cpp`) finds these violations with
`IA64DepCheck.cpp`.

## Modes

| Directive   | Result for a violation                                  |
|-------------|---------------------------------------------------------|
| `.auto`     | The assembler puts a stop before the instruction. This  |
|             | is the default.                                         |
| `.explicit` | The assembler gives a warning and a note at the earlier |
|             | instruction. It does not change the code.               |
| `.default`  | Go back to the default mode (`.auto`).                  |

In an explicit bundle (`{ }`), the assembler gives a warning in the two
modes, because a stop can go only where the template has one.

## Resources

The checks use these resources:

- General registers r1-r127, FP registers f2-f127, predicates p1-p63 and
  branch registers b0-b7. r0, f0, f1 and p0 never conflict.
- Application registers and control registers, as operands.
- The implicit application registers: `ar.ccv` (`cmpxchg`), `ar.csd`
  (`cmp8xchg16`, `ld16`, `st16`), `ar.unat` (`st8.spill`, `ld8.fill`),
  `ar.lc` and `ar.ec` (counted loop branches), `ar.pfs` (calls and
  returns) and `ar.fpsr` (FP operations).
- The status flags of `ar.fpsr`. FP operations write them, and
  `mov r = ar.fpsr` and `fchkf` read them.
- The register stack: `alloc`, `flushrs`, `loadrs`, `cover` and the
  moves to `ar.bsp`, `ar.bspstore` and `ar.rnat`.
- The indirect register files (`rr[]`, `pkr[]`, `pmc[]`, `pmd[]` and the
  others), one resource for each file.
- `psr`, one resource.
- The base register of a load, store or `lfetch` with an increment.

## Exceptions

These pairs do not cause a violation:

- A compare (`cmp`, `tbit`, `tnat`, `tf`) or `mov pr`, then a branch on
  the predicate. An FP compare (`fcmp`, `fclass`) does not have this
  exception.
- A move to a branch register, then a branch through it.
- A move to `ar.pfs`, then a return. Two moves to `ar.pfs`.
- Parallel compares of the same type that write the same predicate. The
  types are `and` (also `andcm`), `or` (also `orcm`), and each target of
  `or.andcm` and `and.orcm`.
- Two FP operations that set the status flags.
- Two instructions with complementary predicates.

## Predicate relations

The assembler keeps a list of the predicate pairs that are never true at
the same time:

- A compare without a parallel type makes its two targets
  complementary. With a qualifying predicate, it does this only if the
  compare is `unc` or the targets were complementary before.
- A write to a predicate removes its relations.
- A label, a branch that is always taken (but not a return) and a move
  to `pr` remove all relations. A call removes the relations of p6-p15.
- `.pred.rel "mutex", p1, p2, ...` (or `.pred.rel.mutex`) makes the
  predicates complementary. `.pred.rel "clear"` removes their relations.
  The assembler accepts `.pred.rel "imply"` and ignores it.

An `unc` compare writes its targets also when its predicate is 0. Thus
complementary predicates do not prevent a violation on its targets.

## Branches

- A branch that is always taken ends the path. The next instructions of
  the group run only after a jump to a label.
- After a branch with a qualifying predicate, the next instructions run
  only if the predicate is 0. Thus the instructions on that predicate
  before the branch do not cause a violation, if no instruction wrote the
  predicate after them.
- The object streamer puts a stop at each label. Thus the group ends at a
  label.

## Differences from GNU as

The rules come from the architecture. A test with random programs checks
them against GNU `as` 2.45 with `-xexplicit`:

- The assembler gives each warning that GNU `as` gives.
- The assembler gives some warnings that GNU `as` does not give. GNU
  `as` knows that some predicates are 0 on a path, and the assembler
  does not. In the `.auto` mode, these extra warnings are extra stops.
  The code stays correct.
- In the `.auto` mode, GNU `as` ignores the stops of the source and
  calculates all stops again. The assembler keeps the stops of the
  source and adds the stops that are necessary. Thus code from the
  compiler does not change.
- The assembler does not check the serialization rules (`srlz.i`,
  `srlz.d`) for system registers, and it does not check each bit of
  `psr` and `ar.fpsr`.
- GNU `as` continues a group after a label. The assembler ends the group
  at the label (see Branches).

## Tests

- `llvm/test/MC/IA64/depcheck.s`: the warnings of the `.explicit` mode.
  The lines are the same as the lines of GNU `as`.
- `llvm/test/MC/IA64/depcheck-auto.s`: the `.auto` mode gives the same
  bytes as the code with the stops written in it.
