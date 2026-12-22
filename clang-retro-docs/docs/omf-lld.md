# DOS, Windows and OS/2 programs with lld

`omf-ld` is an lld linker for DOS, 16-bit Windows and OS/2. It writes:

- An MZ executable (`.EXE`) or a `.COM` file for DOS and CP/M-86, from
  OMF objects.
- An NE file for 16-bit Windows and OS/2 1.x, from OMF objects.
- An LE file for DOS extenders (DOS/32A), from i386 ELF objects.
- An LX file for 32-bit OS/2, from i386 ELF objects and 16-bit OMF
  objects.
- A VxD (an LE virtual device driver) for Windows 3.x, 95, 98 and ME,
  from i386 COFF objects.

clang uses it for these targets by default. It replaces JWlink, which
the toolchain used before. `-fuse-ld=wlink` makes clang use the Open
Watcom linker instead, with Watcom directives.

## Use

```sh
clang --target=i8086-pc-msdos -mcmodel=small hello.c -o hello.exe
clang --target=i8086-pc-msdos -mcmodel=tiny  hello.c -o hello.com
clang --target=i8086-unknown-cpm hello.c -o hello.cmd
clang --target=i8086-pc-win16 -mcmodel=large hello.c -o hello.exe
clang --target=i8086-pc-win16 -shared mylib.c -o MYLIB.DLL
clang --target=i8086-pc-os2 hello.c -o hello.exe
clang --target=i386-pc-msdos hello.c -o hello.exe
clang --target=i386-pc-os2 hello.c -o hello.exe
clang --target=i386-pc-os2 -shared mylib.c -o MYLIB.DLL
```

clang finds `omf-ld` next to itself. To use a different copy, give its
path: `-fuse-ld=/path/to/omf-ld` or `--ld-path=/path/to/omf-ld`.
clang gives `--gc-sections` to the linker. For CP/M-86, clang then runs
`llvm-exe2cmd` on the result.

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
| `--format=windows`, `--format=os2` | Write an NE file for 16-bit Windows or OS/2 1.x. See [NE files](#ne-files). |
| `--format=le`, `--format=lx` | Write an LE or LX file from ELF objects. See [LE and LX files](#le-and-lx-files). |
| `--format=vxd` | Write a Windows VxD from COFF objects. See [VxD files](#vxd-files). |
| `@FILE` | Read more options or Watcom directives from FILE. See [Directive files](#directive-files). |
| `-e SYM`, `--entry=SYM` | The start address. The default is the start address in the first object that has one. |
| `-L DIR`, `-l NAME` | Find a library. `-l NAME` finds `libNAME.a`, `NAME.lib` or `NAME.a`. `-l:FILE` finds `FILE`. |
| `--gc-sections` | Remove code and COMDATs that nothing uses. Data segments are always kept. |
| `--print-gc-sections` | Show what `--gc-sections` removes. |
| `--relax`, `--no-relax` | Make a far call or jump in one frame near (the default is on). |
| `--stack=N` | Make the stack segment at least N bytes. |
| `--Map=FILE` | Write a map file. |
| `--alias=NAME=TARGET` | Make NAME another name for TARGET, if no object defines NAME. This is the `alias` directive of the Watcom linkers. |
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

## NE files

With `--format=windows` or `--format=os2`, the linker writes an NE file:
a DOS stub, the NE header and tables, the segments with their
relocations, and the resources. The output is the same as the output of
JWlink for the same input, except for the order of code from archives.

### Segments

Each frame becomes one NE segment. Segments of a group are in one NE
segment. Consecutive code segments share an NE segment while they fit in
64 KiB, as in an MZ executable. `DGROUP` is the automatic data segment.

The default attributes of an NE segment are:

| Output | Code | Data |
| --- | --- | --- |
| Windows program | fixed | fixed, preload |
| Windows DLL | moveable, shared | moveable, shared, preload |
| OS/2 program or DLL | fixed | fixed |

`--segment-flags=WHAT:ATTR[,ATTR]...` changes the attributes. WHAT is
`code`, `data`, `class=NAME` or the name of a segment. The attributes are
the attributes of the Watcom `segment` directive: `preload`,
`loadoncall`, `moveable`, `fixed`, `discardable`, `nondiscardable`,
`shared`, `nonshared`, `readonly`, `readwrite`, `executeonly`,
`executeread`, `conforming`, `nonconforming`, `iopl` and `noiopl`. The
linker applies the rules for code and data first, then the rules for
classes, then the rules for segments. In a group, an NE segment is
preloaded if one of its segments is preloaded. It is moveable,
discardable, shared, read-only or conforming only if all of its segments
are.

### Relocations

- A fixup to an imported symbol becomes an import relocation, by ordinal
  or by name.
- A segment fixup to a fixed segment becomes a relocation to that
  segment. A segment fixup to moveable code goes through a moveable entry
  in the entry table.
- A far call in one NE segment becomes near with `--relax`, as in an MZ
  executable.

### Imports and exports

- `--import=SYM=MODULE.ORDINAL` or `--import=SYM=MODULE.NAME` imports a
  symbol. The `import` directive and `IMPDEF` comments in objects do the
  same.
- `--export=NAME[.ORDINAL][=SYM][,resident][,private]` exports a symbol.
  The `export` directive and `EXPDEF` comments do the same. clang writes
  an `EXPDEF` comment for each `__export` function.
- An export without an ordinal gets the lowest free ordinal, and its name
  goes in the resident name table. A private export has no name.
- In a Windows DLL, the entries of exported functions use the shared
  data segment.

### Other NE options

| Option | Function |
| --- | --- |
| `--dll` | Make a DLL. A DLL needs no start address. |
| `--heap=N` | The size of the local heap in `DGROUP`. |
| `--stack=N` | The size of the stack. |
| `--protmode` | The program runs only in protected mode. |
| `--windows-version=M.m` | The Windows version that the program expects (default 3.0). |
| `--app-type=fullscreen\|compatible\|pm` | OS/2: the kind of program. |
| `--init-instance`, `--multiple-data` | OS/2: a DLL with data for each process. |
| `--module-name=NAME` | The module name. The default is the output file name without its extension. |
| `--description=TEXT` | The first entry of the nonresident name table. The default is the output file name. |
| `--stub=FILE` | The DOS program at the start of the file. The default stub shows a message. |
| `--alignment=N` | The file alignment of segments and resources. The default is the smallest that is possible. |
| `--resource=FILE` | Windows: add the resources of a 16-bit `.res` file. |

clang gives these options for the target, the Windows version and the
kind of output.

## LE and LX files

`--format=le` and `--format=lx` make 32-bit flat-model files. The
directive `format os2 lx` (or `le`) is the same.

### How the linker makes the file

The link has two steps:

1. The linker runs the lld ELF linker in the same process. The ELF
   linker reads the ELF objects and archives, removes unused sections
   (`--gc-sections`), and writes a static ELF file. It keeps the
   relocations in the output (`--emit-relocs`). A linker script, which
   `omf-ld` makes, sets the layout.
2. The linker reads the ELF file. Each loadable segment becomes an LE or
   LX object. Each kept relocation becomes a fixup.

The layout is:

| Object | Base | Contents | Flags |
|--------|------|----------|-------|
| 16-bit code (only if there is) | 10000h | 16-bit OMF code | read, exec, alias16 |
| Code | next 64 KB | `.text`, `.rodata` | read, exec, big |
| Data | next 64 KB | `.data`, constructors, `.bss`, stack | read, write, big |

The stack is at the end of the data object. ESP is its top. The data
object of a DLL is shared. `segment type data nonshared` makes it not
shared.

### Fixups

- An absolute address (`R_386_32`) is a 32-bit offset fixup.
- A call or jump to a different object or to an import (`R_386_PC32`,
  `R_386_PLT32`) is a self-relative fixup.
- A fixup in an LX program to the program itself is not written. The
  loader always puts a program at its base. LE files and LX DLLs get all
  fixups.
- A fixup that goes across a page boundary is also written in the next
  page.

### Imports and exports

Imports come from import directives and `--import`. An import by name or
by ordinal is correct. The linker gives the ELF linker each import
symbol with the value 0. The linker then finds each relocation to it.

Exports come from export directives, from `--export`, and from the
`.drectve` section of the objects (` -export:NAME`). clang writes this
section for `__declspec(dllexport)`. Ordinals are given as for NE files.

### 16-bit code

The OS/2 libraries (`libos2.a`) contain 16-bit OMF stubs. Each stub
calls a 16-bit DLL function with a far call. The linker:

- Takes the OMF members out of the archives, and gives the ELF linker
  the other members.
- Puts all the OMF code in the 16-bit object.
- Gives the ELF linker the address of each public symbol of the OMF
  code.
- Writes the OMF fixups as 16:16, selector or 16-bit offset fixups.

### Other differences from NE

- The map file (`--Map`) is the map file of the ELF linker.
- `--alignment`, `--multiple-data`, `--protmode`, `--resource` and
  `--windows-version` are errors.
- `--term-instance` (`terminstance`) is only for LX DLLs.

## VxD files

`--format=vxd` makes a VxD from i386 COFF objects and archives, for
example the objects that `clang --config=win95-vxd.cfg -c` makes. The
`vxd-link.py` script of the Windows SDK runs the linker with the correct
options. The directive `format windows vxd [dynamic|static]` is the same.

```sh
omf-ld --format=vxd --vxd-type=dynamic --module-name=HELLO \
  --export=HELLO_DDB.1=_HELLO_DDB -o HELLO.VXD hello.o libvxd.a
```

`--vxd-type` tells how Windows loads the VxD:

| Value | Module flags | Use |
|-------|--------------|-----|
| `win31` (default) | 8020h | Windows 3.x, from `SYSTEM.INI` |
| `static` | 28000h | Windows 95 and later, from `SYSTEM.INI` |
| `dynamic` | 38000h | Windows 95 and later, at run time (VXDLDR) or at startup |

### How the linker makes the file

The link has two steps:

1. The linker runs the lld COFF linker in the same process. The COFF
   linker resolves the symbols, loads the archive members and writes a
   PE image. The linker puts each input section in one of six output
   sections by its name and kind. The COFF linker also writes the
   relocations and the symbols to a file (`/lldlayout`).
2. The linker reads the PE image and that file. Each output section
   that is not empty becomes an object of the VxD.

| Object | Input sections | Flags |
|--------|----------------|-------|
| Locked code | `.text`, `_LTEXT` and all other code | read, exec, preload |
| Init code | `_ITEXT` | read, exec, discardable |
| Pageable code | `_PTEXT` | read, exec |
| Locked data | `.data`, `.rdata`, `.bss`, `_LDATA` and all other data | read, write, shared, preload |
| Init data | `_IDATA` | read, write, shared, discardable |
| Pageable data | `_PDATA` | read, write, shared |

The loader finds the kind of each object from these flags. The names
are not case sensitive, and the linker ignores a `$` and the text after
it.

### Fixups

The loader puts each object at an address of its own. Thus:

- Each absolute address is a 32-bit offset fixup.
- A relative address (a call or a jump) to a different object is a
  self-relative fixup.

### Exports and the header

A VxD exports one symbol, its Device Descriptor Block (DDB), as
ordinal 1. Give it with `--export=NAME_DDB.1=_NAME_DDB`. The linker
writes the device ID and the DDK version of the DDB in the header, at
0C0h and 0C2h.

### Other options

- `--Map` writes a map file in the layout of the Watcom linkers. Its
  objects are `_LTEXT`, `_ITEXT`, `_PTEXT`, `_LDATA`, `_IDATA` and
  `_PDATA`. It has the static symbols too. `mapsym.py` of the Windows SDK
  makes a `.SYM` file from it.
- `--module-name`, `--description`, `--stub` and `--gc-sections` work as
  for other output.
- `--dll`, `--import` and the other NE and LX options are errors.

## Directive files

The SDKs keep imports and exports in Watcom directive files, for example
`windows.lnk`. The linker reads them with `@FILE`, and with
`-Wl,@FILE` from clang. A directive file can contain these directives:

| Directive | Option |
| --- | --- |
| `import NAME MODULE.ORDINAL` | `--import=NAME=MODULE.ORDINAL` |
| `alias NAME=TARGET` | `--alias=NAME=TARGET` |
| `export NAME[.ORDINAL][=SYM] [resident] [private]` | `--export=...` |
| `segment type code\|data ATTR...` | `--segment-flags=code:...` |
| `segment class NAME ATTR...`, `segment NAME ATTR...` | `--segment-flags=...` |
| `format windows\|os2\|dos [le\|lx\|vxd] [dll] [dynamic\|static] [pm] [pmcompatible] [fullscreen] [initinstance] [terminstance]` | `--format=...`, `--dll`, `--vxd-type=...` and the others |
| `name FILE` | `-o FILE` |
| `file FILE`, `library FILE`, `libpath DIR` | an input file, `-L DIR` |
| `option description TEXT, heapsize=N, stack=N, version=M.m, protmode, modname=NAME, stub=FILE, resource=FILE, map=FILE, manyautodata, alignment=N, start=SYM` | the NE options |

Names can be abbreviated as in the Watcom linkers. A `#` starts a
comment. The linker ignores `debug`, `disable` and the options that have
no function in `omf-ld` (`quiet`, `eliminate`, `caseexact` and others).
It shows a warning for other options.

## Results

The `dos-sdk` tests pass with `omf-ld` in all memory models at `-O0`,
`-Os` and `-O2`. The `win16-sdk` tests and the 16-bit `os2-sdk` examples
build with `omf-ld` and with JWlink with the same results. The NE headers,
segment attributes, imports, entries and resources are the same. For the huge-model `demangle` test, the two programs
are almost the same:

| Linker | File size | Relocations | Link time |
| --- | --- | --- | --- |
| JWlink | 227662 bytes | 2380 | 0.011 s |
| `omf-ld` | 227740 bytes | 2398 | 0.012 s |
| `omf-ld --no-relax` | 230796 bytes | 3164 | 0.012 s |

## Limits

- A VxD can not contain OMF objects. It has no resources (add a
  version resource after the link, as `vxd-link.py --version` does).
- LE and LX files can not contain OMF objects other than 16-bit code
  for OS/2.
- LE and LX files have no resources and no debug information.
- OS/2 resources are not supported. Add them after the link with
  `os2rc.py` of the OS/2 SDK.
- Imports come from import directives, `--import` and `IMPDEF` comments.
  The linker does not read import libraries of the Watcom kind (OMF
  libraries with an import dictionary).
- A self-relative fixup to a different NE segment is an error.
- Overlays are not supported.
- Debug information is not written to the output.
- Iterated data (`LIDATA`) with fixups, and iterated COMDATs, are an
  error.
