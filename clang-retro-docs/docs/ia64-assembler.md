# IA-64 integrated assembler

The integrated assembler of the IA-64 back end writes ELF objects. It
also reads IA-64 assembly in the GNU `as` syntax. The objects are the
same as the GNU `as` 2.45 objects, but some bundle templates can be
different.

## Use

```sh
llc -mtriple=ia64-unknown-linux-gnu -filetype=obj prog.ll -o prog.o
llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj prog.s -o prog.o
clang --target=ia64-unknown-linux-gnu -O2 -c prog.c
```

Clang uses the integrated assembler by default for `.c`, `.s` and `.S`
files and for inline assembly. `-fno-integrated-as` selects GNU `as`
(in its explicit-stop mode, `-x`). The picolibc sysroot and the Linux
tests of unix-sdk build and pass with no GNU `as` on `PATH`.

## Design

- The encoder (`IA64MCCodeEmitter`) encodes one instruction of the code
  generator into one 41-bit slot. The `movl` and `brl` instructions use
  two slots.
- The assembly parser (`IA64AsmParser`) reads one statement:
  `[(qp)] mnemonic[.completers] [targets =] sources [;;]`. It finds the
  forms of the mnemonic in `IA64AsmTable.def`, selects the first form
  that the operands match, and encodes the slot.
- `IA64AsmTable.def` has 1,645 forms. Each line gives the mnemonic, the
  field of each operand, the unit and the base encoding. The pseudo-ops
  of GNU `as` (such as `mov`, `cmp.gt`, `fadd`, `shl` with a count) are
  forms of the real instructions. Each form was checked against GNU `as`
  2.45 with three sets of operands.
- The object streamer (`IA64ELFStreamer`) puts the instructions into
  128-bit bundles. For each bundle, it tries all templates and keeps the
  template that holds the most instructions. It puts each `;;` stop on a
  template stop. A call ends its bundle, because the call returns to the
  next bundle. A loop branch (`br.cloop`, `br.ctop`, `br.cexit`,
  `br.wtop`, `br.wexit`) goes only in slot 2. A label, data, an alignment
  or a section change starts a new bundle. The packer is in
  `IA64Bundle.h`, because the compiler uses it too (refer to "Bundle
  order" in [IA-64 code generation](ia64-codegen.md)).
- Data, an alignment and a section change also end the instruction group.
  A label does not end the group, as in GNU `as`. The streamer keeps the
  last bundle before a label until the next instruction or directive. A
  `;;` right after the label sets the stop at the end of that bundle.
- `{` and `}` with a template directive (`.mii`, `.mlx` and the others)
  make an explicit bundle. A `;;` in the bundle selects the template with
  a stop at that place.
- A fixup in an instruction has the offset bundle + slot. The relocation
  has the same offset, as in GNU `as` objects.
- The object writer selects the `R_IA64_*` relocation from the
  instruction format and the specifier, such as `@ltoff` or `@fptr`.
- The object streamer writes the unwind sections. Refer to
  [Unwind sections](#unwind-sections).

## Unwind sections

The unwind directives make the `.IA_64.unwind` table and the
`.IA_64.unwind_info` blocks. `gdb` and the system unwinder read them for
backtraces. The bytes and the relocations are the same as the GNU `as`
2.45 bytes when the code is the same.

- Each directive gets the slot of the next instruction. A region
  directive (`.prologue` or `.body`) gets the slot after the previous
  instruction, as in GNU `as`, so the nops between the two instructions
  are in the new region.
- At `.endp`, `IA64UnwindInfo` writes the descriptors of each region in
  the order of the directives: R1 or R3 for the region, P7 and P3 for
  `.save` and `.fframe`, B1 to B4 for `.restore`, `.label_state` and
  `.copy_state`. The header has version 1 and the length in 8-byte
  words. The block has zeros at the end to an 8-byte boundary.
- The table entry has three `@segrel` values: the start and the end of
  the procedure and its information block.
- A procedure in `.text.foo` uses `.IA_64.unwind.text.foo` and
  `.IA_64.unwind_info.text.foo`. If `.text.foo` is in a COMDAT group,
  the two sections are in the group too. The table has the type
  `SHT_IA_64_UNWIND` and the flag `SHF_LINK_ORDER`. Its `sh_link` and
  `sh_info` give the text section.
- A procedure without `.prologue` or `.body` gets no entry, as in GNU
  `as`.
- `.proc` makes its names functions (`STT_FUNC`). `.endp` gives them a
  size if they have no size.

Supported directives: `.proc`, `.endp`, `.prologue` (without operands),
`.body`, `.save` (`ar.pfs`, `rp`, `pr`, `ar.lc`, `ar.unat` and `ar.fpsr`
to a general register), `.fframe`, `.restore sp` (with an optional
epilogue count), `.label_state`, `.copy_state`, `.vframe` (to a general
register), `.spillsp` and `.spillpsp` (for `r4`-`r7`), `.personality` and `.handlerdata`. The
other unwind directives (such as `.spill` and `.unwabi`) are errors,
because the unwind information would be wrong without them.

`.personality` puts the address of the personality routine after the
unwind descriptors, with an `R_IA64_LTOFF_FPTR64LSB` relocation, and
sets the `EHANDLER` and `UHANDLER` flags. The data after `.handlerdata`
goes into the unwind information section after the personality address,
until `.endp`. The output is the same as the output of GNU `as`.

## Syntax

- Registers: `r0`-`r127`, `f0`-`f127`, `p0`-`p63`, `b0`-`b7`, the
  aliases `gp`, `sp`, `tp` and `rp`, the stacked names `in0`, `loc0` and
  `out0` (from the last `alloc` or `.regstk`), `ar.*` and `cr.*`.
- A `#` after a symbol name marks it as a symbol, as in GNU `as`. It is
  not part of the name.
- Specifiers: `@ltoff`, `@fptr`, `@gprel`, `@tprel`, `@dtprel`,
  `@dtpmod`, `@segrel`, `@secrel`, and `@ltoff(@fptr(x))` and the other
  linkage-table forms.
- Data: `data1`, `data2`, `data4`, `data8` (aligned; add `.ua` for
  unaligned data), `real4`, `real8`, `string` and `stringz`.
- `.psr`, `.radix` and `.pred.rel` are read but have no effect.

## Instruction set

`IA64AsmTable.def` has the instruction forms. Part 1 has the integer,
memory, floating-point, branch and basic system instructions. Part 2 adds:

- Parallel compares with zero (`cmp.lt.and p1, p2 = r0, r3` and the
  others).
- Multimedia: `padd`, `psub`, `pavg`, `pavgsub`, `pcmp`, `pshladd2`,
  `pshradd2`, `pmpy2`, `pmpyshr2`, `pack`, `unpack`, `pmin`, `pmax`,
  `psad1`, `mux1`, `mux2`, `pshl` and `pshr`.
- Speculation checks: `chk.s.i`, `chk.s.m`, `chk.s` and `chk.a`, and
  `fchkf`. Their targets use `R_IA64_PCREL21M`, `R_IA64_PCREL21B` and
  `R_IA64_PCREL21F`, as GNU `as` writes them.
- Paired floating-point loads (`ldfps`, `ldfpd`, `ldfp8`).
- 16-byte accesses (`ld16`, `st16`, `cmp8xchg16`), `clz`, `mpy4`,
  `mpyshl4`, `tf` and `vmsw`.
- System and TLB instructions: `probe`, `itc`, `itr`, `ptc`, `ptr`,
  `thash`, `ttag`, `tak`, `tpa`, and moves to and from the indirect
  register files (`rr[r3]`, `dbr`, `ibr`, `pkr`, `pmc`, `pmd`, `msr`,
  `cpuid`, `dahr`). A stop follows `itc` and `ptc.g`/`ptc.ga`, as GNU
  `as` does.
- `hint`, and `nop.x`, `break.x` and `hint.x` with a 62-bit immediate.
- Parallel floating-point: `fpcmp`, `fpmin`, `fpmax`, `fpamin`, `fpamax`,
  `fpcvt`, `fpmerge`, `fprcpa`, `fprsqrta`, `fpmpy`, `fpnmpy`, `fpabs`,
  `fpneg`, `fpnegabs`, `fswap.nl`, `fswap.nr` and `fsxt`.

The list of forms comes from the instructions that GNU `objdump` decodes
from random slots of each unit. Each form was checked against GNU `as`
2.45 with three sets of operands.

The parser also accepts these pseudo-ops of GNU `as`:

- `br.<hints>` and `brl.<hints>` (for example `br.sptk`), which are
  `br.cond.<hints>` and `brl.cond.<hints>`.
- The inverse parallel compares: `<rel>.andcm`, `<rel>.orcm` and
  `<rel>.and.orcm` of `cmp`, `cmp4`, `tbit` and `tnat`.
- `chk.s r2, target` and `hint` with no unit. The slot gives the unit.
- `mov pr = r2` with no mask (all predicates).
- The FP class names of `fclass`: `@pos`, `@neg`, `@zero`, `@unorm`,
  `@norm`, `@inf`, `@snan`, `@qnan` and `@nat`, joined with `|`.

## Dependency checks

The assembler finds the dependency violations of each instruction group.
In the `.auto` mode (the default), it puts a stop before an instruction
that violates a dependency. In the `.explicit` mode, it gives a warning.
Refer to [ia64-dependency-checks.md](ia64-dependency-checks.md) for the
rules and the differences from GNU `as`.

## Limits

- The dependency checks do not find all violations. Refer to
  [ia64-dependency-checks.md](ia64-dependency-checks.md). The code
  generator puts the stops in its output, and it puts a stop before and
  after each inline assembly statement. The assembler adds a stop before
  `alloc` and after `srlz.i`, `flushrs`, `cover`, `clrrrb` and `rfi`, as
  GNU `as` does.
- The unwind information needs the size of each procedure. Data of
  unknown size in a procedure (such as `.skip` with a symbol difference)
  is an error.
- No `ld8.mov` (`@ltoffx`), no rotating register names (`.rotr`,
  `.rotf`, `.rotp`) and no instructions with branch tags (`brp`,
  `mov.ret b = r, tag`).
- `hint` with no unit takes only 0 and `@pause`, and it does not go in
  the L slot of an MLX bundle.
- No `lfetch.count` and no `mov dahr = imm` (Itanium 9500). `hint.m`
  takes only 0 (`@pause`).
- The DWARF line table has one row for each bundle.
- Text output (`llvm-mc` without `-filetype=obj`) shows the encoded slot
  of each parsed instruction, not the instruction.

## Tests

- `llvm/test/MC/IA64`: the instruction formats, bundles and stops, the
  relocations, the unwind sections and the errors. `insns2.s` has one
  form of each instruction of part 2 of the table, with the bytes of GNU
  `as`. `pseudo.s` has the pseudo-ops. `depcheck.s` and
  `depcheck-auto.s` have the dependency checks.
- `llvm/test/CodeGen/IA64/obj-*.ll`: objects from the code generator.
