# Windows NT on PowerPC

This page tells how the compiler and lld build code for Windows NT 3.51 and
4.0 on PowerPC. NT on PowerPC runs in little-endian mode.

## Triples

| Triple | Headers and libraries | C++ ABI |
| --- | --- | --- |
| `powerpcle-w64-windows-gnu` | MinGW-w64 (the win32-sdk `win-ppc` sysroot) | Itanium |
| `powerpcle-pc-windows-msvc` | Microsoft-style | Microsoft |

Both triples define `_WIN32`. The `msvc` triple also defines `_M_PPC` as
`601`. The `gnu` triple also defines `_PPC_`.

The default CPU is the 601. Use `-mcpu=603` or `-mcpu=604` to tune for a
later CPU.

## Data types

* `char` is signed.
* `int`, `long` and pointers are 32 bits. `size_t` is `unsigned int`.
* `long double` is the same as `double`.
* `double` and `long long` have 8-byte alignment.
* `wchar_t` is 16 bits.

## Registers

| Register | Use |
| --- | --- |
| r1 | Stack pointer. Keep it 8-byte aligned. |
| r2 | TOC pointer of the module. |
| r3 to r10 | Arguments. r3 also holds the return value. |
| r13 | Reserved for the system. Do not change it. |
| r14 to r31 | Saved by the callee. |
| f1 to f13 | Floating-point arguments. f1 holds the return value. |
| f14 to f31 | Saved by the callee. |
| cr2 to cr4 | Saved by the callee. |

## Function descriptors

Each function `f` has two symbols:

* `f` is the function descriptor. It is two words: the address of the
  first instruction and the TOC base of the module.
* `..f` is the first instruction.

The compiler puts the descriptor in the section of the function, just
before the code. A function pointer, the entry point of the image and each
exported function refer to the descriptor. A direct call goes to `..f`.

## The TOC

The compiler puts the TOC entries of an object in the section `.toc`. Each
entry is one word with the address of a variable, a function descriptor or
a constant. Code loads an entry with `lwz rN, entry@toc(r2)`. The
relocation is `IMAGE_REL_PPC_TOCREL16` with the `TOCDEFN` flag.

lld puts all `.toc` sections together in `.rdata`. It defines `.TOC.` as
the start of the first `.toc` section plus 0x8000. Thus a signed 16-bit
offset from r2 gets to 64 KB of TOC entries. A larger TOC causes a link
error.

## Calls

A call to a function in another object is `bl ..f` and then `nop`. A call
through a pointer loads the descriptor, saves r2 at `4(r1)`, loads the new
TOC from the descriptor, calls the code with `bctrl` and then restores r2
with `lwz r2, 4(r1)`.

Arguments go in r3 to r10 and f1 to f13. Each argument also has a word in
the parameter area. An argument of 8 bytes or more starts on an 8-byte
boundary of the parameter area. Thus a `double` or `long long` uses an even
pair of argument words.

A structure that is passed by value also starts on an 8-byte boundary when
it has 8 bytes or more. It takes only the words that it fills: the next
argument uses the word after the structure. For example, a 12-byte
structure after an `sret` pointer goes in r5 to r7 (r4 is skipped), and
the next argument goes in r8.

A descriptor has no environment pointer. Thus a call through a pointer
does not load r11.

`va_list` is a pointer into the parameter area.

## Stack frames

* The caller has a 24-byte linkage area at the bottom of its frame. The
  word at `4(r1)` holds the TOC of the caller during a call through import
  glue or a pointer.
* A function saves LR in its own frame, in the word just below the
  incoming stack pointer. It saves CR in the word below LR. It must not
  write the linkage area of its caller.
* The 232 bytes below the stack pointer are a red zone.
* A frame larger than 4 KB touches each page in order, from the top down,
  because NT grows the stack one guard page at a time.

## DLL imports

An import library for PowerPC gives three symbols for a function `f`:
`__imp_f` (the IAT slot), `..f` (the import glue) and `f` (a descriptor).
Make an import library with `llvm-dlltool -m ppc`.

lld makes the glue for each used import:

```
lwz   r11, entry(r2)   # TOC entry: the address of the IAT slot
lwz   r11, 0(r11)      # the descriptor of the DLL function
lwz   r12, 0(r11)      # its code
stw   r2, 4(r1)        # save the TOC of the caller
mtctr r12
lwz   r2, 4(r11)       # the TOC of the DLL
bctr
```

lld also adds the TOC entry of the glue to the `.toc` area. When a `bl`
goes to the glue and the next instruction is `nop`, lld changes the `nop` to
`lwz r2, 4(r1)`, so that the caller gets its TOC back. The descriptor `f`
holds the glue and the TOC of the image, for code that takes the address of
`f`.

A `.def` line `g == f` makes `g` another name for the import `f`. The
import library then has weak aliases for `g`, `__imp_g` and `..g`. A call
to `..g` thus goes to the glue of `f`.

## The function table

The compiler writes one `.pdata` entry for each function. The entry has
five words: the address of the code `..f`, the address after the last
instruction, the exception handler (0), the handler data (0) and the
address after the prologue. The system unwinder reads the prologue to
undo it. Thus the compiler keeps the prologue instructions together at
the start of the function, and it does not use shrink-wrapping. lld sorts
the entries by address.

## Debug information

The compiler writes DWARF (the default of the `gnu` triples) or CodeView
(`-gcodeview`, and the default of the `msvc` triples). CodeView gives the
CPU type `PPC601` and the register numbers of the CodeView `CV_PPC_`
registers. lld writes a PDB with `-Wl,--pdb=FILE` (MinGW) or `/debug`.

## C++ exceptions and thread-local variables

C++ exceptions use DWARF unwind tables, as on 32-bit x86 MinGW. The
compiler writes CFI directives, and the COFF object writer makes an
`.eh_frame` section from them. The personality function is
`__gxx_personality_v0`. The `.eh_frame` section contains code addresses
(`..f`) for the functions and a descriptor address for the personality
function. libunwind finds the section in the image (the PE section name is
`.eh_fram`). The `.pdata` table is for the system unwinder only.

The clang driver selects the DWARF exception model for the `gnu` triples.
With `llc`, give `-exception-model=dwarf`.

Thread-local variables use emulated TLS: the compiler calls
`__emutls_get_address` from the compiler-rt builtins. Emulated TLS is the
default for this target. Native TLS is not supported.

## Run-time library

compiler-rt builds its builtins library for `powerpcle` (the generic C
files). The win32-sdk `win-ppc` sysroot installs it as `libgcc.a` and as
`libclang_rt.builtins-powerpcle.a`.

## Relocations

lld applies these relocations: `ADDR32`, `ADDR32NB`, `ADDR16`, `REFLO`,
`ADDR24`, `ADDR14`, `REL24`, `REL14`, `TOCREL16`, `TOCREL14`, `SECTION` and
`SECREL`. It writes `HIGHLOW` base relocations for `ADDR32`, the TOC
entries of the glue and the import descriptors.

## Limits

* Thread-local variables use emulated TLS only.
* C++ exceptions use DWARF unwind tables only. Windows structured
  exception handling (SEH) and the MSVC C++ ABI are not supported.
* A frame larger than 4 KB has its stack probe loop in the prologue. The
  `.pdata` entry of such a function ends the prologue before the loop, so
  the system unwinder cannot unwind through it correctly.
* `TOCREL16` relocations without `TOCDEFN` (TOC slots that the linker
  makes, from other compilers) are not supported.
