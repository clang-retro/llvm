# DOS programs with lld

`omf-ld` is an lld linker for 16-bit DOS. It reads OMF objects and
archives, and writes an MZ executable (`.EXE`) or a `.COM` file. clang
uses it for DOS and CP/M-86 when you give `-fuse-ld=lld`. JWlink stays
the default linker.

## Use

```sh
clang --target=i8086-pc-msdos -mcmodel=small -fuse-ld=lld hello.c -o hello.exe
clang --target=i8086-pc-msdos -mcmodel=tiny  -fuse-ld=lld hello.c -o hello.com
clang --target=i8086-unknown-cpm -fuse-ld=lld hello.c -o hello.cmd
```

clang finds `omf-ld` next to itself. To use a different linker, give
its path: `-fuse-ld=/path/to/omf-ld` or `--ld-path=/path/to/omf-ld`.
clang gives `--gc-sections` to the linker. For CP/M-86, clang then runs
`llvm-exe2cmd` on the result, as with JWlink.

lld cannot link 16-bit Windows or OS/2 programs yet. For these targets,
`-fuse-ld=lld` is an error. Use JWlink.

To run the linker directly:

```sh
omf-ld -o hello.exe crt0.obj hello.o -L$SYSROOT/lib/small -lc --Map=hello.map
```

`omf-ld` is a link to `lld`. `lld -flavor omf` is the same.

## Options

| Option | Function |
| --- | --- |
| `-o FILE` | The output file. |
| `--format=exe`, `--format=com` | Write an MZ executable (the default) or a `.COM` file. |
| `-e SYM`, `--entry=SYM` | The start address. The default is the start address in the first object that has one. |
| `-L DIR`, `-l NAME` | Find a library. `-l NAME` finds `libNAME.a`, `NAME.lib` or `NAME.a`. `-l:FILE` finds `FILE`. |
| `--gc-sections` | Remove code and COMDATs that nothing uses. Data segments are always kept. |
| `--print-gc-sections` | Show what `--gc-sections` removes. |
| `--relax`, `--no-relax` | Make a far call or jump in one frame near (the default is on). |
| `--stack=N` | Make the stack segment at least N bytes. |
| `--Map=FILE` | Write a map file. |
| `--allow-multiple-definition` | Keep the first definition of a duplicate symbol. Without it, a duplicate is an error. |
| `--error-limit=N`, `--verbose`, `--version`, `--help` | The usual lld options. |

`--start-group` and `--end-group` have no effect. The linker always
searches all archives again until it finds no more symbols, so the order
of archives is not important.

## Objects

The linker accepts the OMF records that the clang-retro OMF writer and
the usual DOS assemblers make:

- Segments (`SEGDEF`), groups (`GRPDEF`), public and local symbols
  (`PUBDEF`, `LPUBDEF`), external symbols (`EXTDEF`, `LEXTDEF`), and
  communal variables (`COMDEF`).
- COMDATs (`COMDAT`). A COMDAT with "no duplicates" selection is a strong
  definition. All other selections are "pick any". A strong definition
  replaces a "pick any" definition of the same name, in all orders of
  input files.
- Weak externals (`WKEXT`) and aliases (`ALIAS`). A weak external does
  not load an archive member.
- Data (`LEDATA`, `LIDATA`) and fixups (`FIXUPP`). The location types are
  low byte, high byte, 16-bit offset, segment base, 16:16 pointer and
  32-bit offset. Self-relative and segment-relative fixups are supported.
  The frame methods are segment, group, external symbol, location and
  target.

The linker shows an error for a record or fixup that it does not support.
It ignores debug segments (classes `DWARF`).

## Layout

The linker puts segments in the order of their classes, in the order that
it first sees each class. Public segments of the same name and class are
combined. Communal variables go in the segment `c_common` (class `BSS`)
in `DGROUP`.

- The frame of a group is the paragraph of its first byte. All segments
  of a group must fit in 64 KiB from the frame.
- Consecutive segments in no group share a frame while they fit in
  64 KiB: code with code, and data with data of the same alignment. The
  Watcom linkers do the same, and show these segments in the group
  `AUTO` in the map. Thus a far call to a function in a different module
  can be in one frame.
- `BSS` and `STACK` segments at the end of the image are not in the file.
  The MZ header gives their size in the minimum allocation.

## Far calls

With `--relax`, the linker changes a far call or jump to a target in the
same frame:

| Before | After |
| --- | --- |
| `CALL FAR seg:off` (`9A off seg`) | `NOP; PUSH CS; CALL NEAR` (`90 0E E8 rel`) |
| `JMP FAR seg:off` (`EA off seg`) | `JMP NEAR; MOV AX,AX` (`E9 rel 89 C0`) |

The called function returns with `RETF`. `PUSH CS` gives it the segment
to return to. The new code needs no MZ relocation and is faster on the
8086. The size of the code does not change.

## Output

- An MZ executable has one relocation for each segment base fixup. The
  stack is the segment of class `STACK`. If there is no stack segment,
  the linker shows a warning.
- A `.COM` file starts at offset 100h. The start address must be
  `0000:0100`, and segment fixups are an error.
- The map file has the format of the Watcom map file: a segment table,
  the symbols of each module and a summary. The map parsers of the
  benchmarks read both formats.

## Results

The `dos-sdk` tests pass with `omf-ld` in all memory models at `-O0`,
`-Os` and `-O2`. For the huge-model `demangle` test, the two programs
are almost the same:

| Linker | File size | Relocations | Link time |
| --- | --- | --- | --- |
| JWlink | 227662 bytes | 2380 | 0.011 s |
| `omf-ld` | 227740 bytes | 2398 | 0.012 s |
| `omf-ld --no-relax` | 230796 bytes | 3164 | 0.012 s |

## Limits

- 16-bit Windows (NE), OS/2 (NE, LE, LX) and VxD (LE) output are not
  supported.
- Overlays are not supported.
- Debug information is not written to the output.
- Iterated data (`LIDATA`) with fixups, and iterated COMDATs, are an
  error.
