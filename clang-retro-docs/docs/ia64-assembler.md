# IA-64 integrated assembler

The integrated assembler of the IA-64 back end writes ELF objects. It
also reads IA-64 assembly in the GNU `as` syntax. The objects are the
same as the GNU `as` 2.45 objects, but some bundle templates can be
different.

## Use

```sh
llc -mtriple=ia64-unknown-linux-gnu -filetype=obj prog.ll -o prog.o
llvm-mc -triple=ia64-unknown-linux-gnu -filetype=obj prog.s -o prog.o
clang --target=ia64-unknown-linux-gnu -fintegrated-as -O2 -c prog.c
```

With `-fintegrated-as`, clang assembles `.s` and `.S` files and inline
assembly too. The picolibc sysroot and the Linux tests of unix-sdk build
and pass with `-fintegrated-as` and no GNU `as`.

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
  next bundle. A label, data, an alignment or a section change starts a
  new bundle.
- `{` and `}` with a template directive (`.mii`, `.mlx` and the others)
  make an explicit bundle. A `;;` in the bundle selects the template with
  a stop at that place.
- A fixup in an instruction has the offset bundle + slot. The relocation
  has the same offset, as in GNU `as` objects.
- The object writer selects the `R_IA64_*` relocation from the
  instruction format and the specifier, such as `@ltoff` or `@fptr`.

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
- The unwind directives (`.proc`, `.prologue`, `.save`, `.body` and the
  others) and `.psr`, `.radix` and `.pred.rel` are read but have no
  effect.

## Limits

- The assembler does not add stops for dependencies (the `-xauto` mode
  of GNU `as`). The source must have a `;;` where a dependency needs one.
  The code generator puts these stops in its output, and it puts a stop
  before and after each inline assembly statement. The assembler adds a
  stop before `alloc` and after `srlz.i`, `flushrs`, `cover`, `clrrrb` and
  `rfi`, as GNU `as` does.
- No `.IA_64.unwind` sections. Use GNU `as` if you need backtraces
  through IA-64 unwind tables.
- No `chk`, `ld8.mov` (`@ltoffx`), `break.x`, `nop.x`, rotating register
  names or multimedia (`padd` and the others) instructions.
- The DWARF line table has one row for each bundle.
- Text output (`llvm-mc` without `-filetype=obj`) shows the encoded slot
  of each parsed instruction, not the instruction.

## Tests

- `llvm/test/MC/IA64`: the instruction formats, bundles and stops, the
  relocations and the errors.
- `llvm/test/CodeGen/IA64/obj-*.ll`: objects from the code generator.
