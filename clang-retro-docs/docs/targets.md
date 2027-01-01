# Targets

Each target has a toolchain in clang's driver, which finds the target's
sysroot, picks the linker and turns the linked program into the system's
executable format. The sysroot is `--sysroot=`, or by default a directory
named after the target next to clang's `bin/` directory, which is where
the [toolchain package](https://clang-retro.github.io/toolchain/toolchain/)
puts it.

| System | Triple | Objects | Linker | Output | SDK |
| --- | --- | --- | --- | --- | --- |
| MS-DOS | `i8086-pc-msdos` | OMF | lld (`omf-ld`) | `.COM` (tiny model) or MZ `.EXE` | [dos-sdk](https://clang-retro.github.io/dos-sdk/) |
| Windows 1.x to 3.x | `i8086-pc-win16`, `i8086-pc-win16X.YY` | OMF | lld (`omf-ld`) | NE program or DLL | [win16-sdk](https://clang-retro.github.io/win16-sdk/) |
| CP/M-86 | `i8086-unknown-cpm` | OMF | lld (`omf-ld`), then `llvm-exe2cmd` | CMD program (8080 or small model) | [cpm-sdk](https://github.com/clang-retro/cpm-sdk) |
| CP/M-80 (Z80, 8080) | `z80-unknown-cpm`, `i8080-unknown-cpm` | ELF | lld with `cpm80.ld`, then `llvm-objcopy` | `.COM` program | [cpm-sdk](https://github.com/clang-retro/cpm-sdk) |
| OS/2 1.x | `i8086-pc-os2` | OMF | lld (`omf-ld`) | NE program | [os2-sdk](https://clang-retro.github.io/os2-sdk/) |
| OS/2 2.0 to 4.x, ArcaOS | `i386-pc-os2` | ELF | lld (`omf-ld`) | LX program or DLL | [os2-sdk](https://clang-retro.github.io/os2-sdk/) |
| Win32s, NT 3.1 to 11, 95/98/ME | `i386-pc-windowsX.Y-gnu` (and `i486`, `i586`, `i686`, `x86_64`) | COFF | lld | PE | [win32-sdk](https://clang-retro.github.io/win32-sdk/) |
| Windows CE 5.0 to 7, Windows Mobile 5 to 6.5 | `armv4t-pc-wince5.0-gnu` (and later ARM), `i486-pc-wince5.0-gnu`, `mipsel-pc-wince5.0-gnu`, `sh3-pc-wince5.0-gnu`, `sh4-pc-wince5.0-gnu` | COFF | lld | PE (subsystem Windows CE) | [wince-sdk](https://github.com/clang-retro/wince-sdk) |
| AmigaOS (Kickstart 1.3 to 3.x) | `m68k-amigaos` | ELF | lld with `amiga.ld`, then `llvm-elf2hunk` | Hunk executable | [amiga-sdk](https://clang-retro.github.io/amiga-sdk/) |
| Atari ST, STe, TT, Falcon | `m68k-atari-tos` | ELF | lld with `tos.ld`, then `llvm-elf2tos` | GEMDOS PRG | [atari-sdk](https://clang-retro.github.io/atari-sdk/) |
| Philips CD-i (CD-RTOS), OS-9/68K | `m68k-cdi`, `m68k-os9` | ELF | lld with `os9.ld`, then `llvm-elf2os9` | OS-9 program module | [cdi-sdk](https://clang-retro.github.io/cdi-sdk/) |
| Classic Mac OS, 68k | `m68k-apple-macos` | ELF | `<triple>-ld` (Retro68) | application | [mac-sdk](https://clang-retro.github.io/mac-sdk/) |
| Classic Mac OS, PowerPC | `powerpc-apple-macos9` | ELF | `<triple>-ld` (Retro68) | PEF application | [mac-sdk](https://clang-retro.github.io/mac-sdk/) |
| Windows NT 3.51 and 4.0, PowerPC | `powerpcle-w64-windows-gnu`, `powerpcle-pc-windows-msvc` | COFF | lld | PE | [win32-sdk](https://clang-retro.github.io/win32-sdk/); refer to [Windows NT on PowerPC](powerpc-winnt.md) |
| Mac OS X 10.0 to 10.5, PowerPC | `powerpc-apple-darwin`, `powerpc-apple-macosx10.X` | Mach-O | `ld64` | Mach-O | [dos-sdk: Mac OS X](https://clang-retro.github.io/dos-sdk/mac/macosx/) |
| SGI IRIX 5.3 and 6.x, MIPS | `mips-sgi-irix6.5` (o32), `mips64-sgi-irix6.5` with `-mabi=n32` or `-mabi=64` | ELF | lld | ELF program | [picolibc: IRIX](https://clang-retro.github.io/picolibc/irix/) |
| SCO UnixWare 2 and later, OpenServer 5 and later | `i386-pc-sco` | ELF | lld | static SVR4 ELF program | [sco-sdk](https://github.com/clang-retro/sco-sdk) |
| IBM AIX PS/2 1.1 to 1.3 | `i386-ibm-aixps2` | ELF | lld with `aixps2.ld`, then `llvm-elf2coff` | static i386 COFF program | [aix-sdk](https://github.com/clang-retro/aix-sdk) |
| NeXTSTEP 3, OPENSTEP 4 (68k, i386) | `m68k-next-nextstep3`, `i386-next-nextstep3` (or `openstep4.2`) | Mach-O | `ld_classic` (Apple cctools 877.8) | static Mach-O program | [nextstep-sdk](https://github.com/clang-retro/nextstep-sdk) |
| Windows NT 4.0, MIPS | `mipsel-pc-windows4.0-gnu` | COFF | lld | PE | [win32-sdk](https://clang-retro.github.io/win32-sdk/) |
| Windows NT 3.1 to 4.0, DEC Alpha (experimental, not complete) | `alpha-pc-windows4.0-gnu` | COFF | none yet | none yet | none yet; refer to [DEC Alpha](alpha.md) |
| 6502 computers and consoles: Apple II, Atari 8-bit, Commodore 64, NES and more | `mos` (with `mos-PLATFORM-clang`) | ELF | lld with the platform's `link.ld` | the platform's format (for example PRG, NES or XEX) | [mos-sdk](https://github.com/clang-retro/mos-sdk) |
| Linux on Itanium (experimental) | `ia64-unknown-linux-gnu` | ELF (GNU `as`) | GNU `ld` | ELF program | none yet; refer to [IA-64](ia64.md) |
| SuperH SH-1 to SH-4A, SH-2A, SH-DSP, J2 and SH-5 (experimental; SH-5 assembler only) | `sh4-unknown-elf`, `sh3-unknown-elf`, `sheb-unknown-elf` (SH-2A), `sh4-unknown-linux-gnu` | ELF | GNU `ld` | ELF program | none yet; refer to [SuperH](superh.md) |

## MS-DOS, 16-bit Windows and OS/2 1.x

One toolchain builds all three. Code is compiled to OMF objects for the
memory model given by `-mcmodel=` (`tiny`, `small`, the default,
`medium`, `compact`, `large` or `huge`), and linked by lld (`omf-ld`,
next to clang). `-fuse-ld=wlink` uses the Open Watcom linker instead,
which takes Watcom directives. The sysroot has one library
directory per model, `lib/<model>/`, with `crt0.obj` and the default
libraries; Windows uses `lib/win16/<model>/`, and OS/2 `lib/os2/<model>/`.

- `-shared` makes a Windows or OS/2 DLL.
- The version after `win16` in the triple is the oldest Windows the
  program runs on (`i8086-pc-win163.10` for 3.1, `win161.01` for 1.x),
  and selects the matching import list and NE header fields.
- `-msize-t=16` with `-mcmodel=huge` is the `huge16` model of Open Watcom.

The [dos-sdk documentation](https://clang-retro.github.io/dos-sdk/dos/)
describes the models, the keywords and the C library in detail.

## CP/M-86

`i8086-unknown-cpm` uses the same toolchain, with the sysroot
`i8086-cpm/`, and defines `__CPM__` and `__CPM86__` instead of
`__MSDOS__`. CP/M-86 cannot fix up segment addresses, so only the `tiny`
and `small` models are accepted. The linker writes a `.COM` file (tiny)
or an MZ `.EXE` file (small) to a temporary file, and
[`llvm-exe2cmd`](tools.md#llvm-exe2cmd) turns it into the CMD program:
the 8080 model from a `.COM` file, a code and a data group from an
`.EXE` file. The default output is `a.cmd`.

## CP/M-80

`z80-unknown-cpm` and `i8080-unknown-cpm` use the
[Z80 backend](z80.md). The sysroots are `z80-cpm/` and `i8080-cpm/`; the
macros are `__CPM__` and `__CPM80__`, with `__i8080__` and `__8080__` on
both and `__z80__` and `__Z80__` on the Z80. The driver links with lld at
`0100h`, with the sysroot's `cpm80.ld` (or `--image-base=0x100` without
one), `crt0.o` first, then `-lc` and the builtins, and `llvm-objcopy -O
binary` writes the `.COM` file: `a.com` by default. `-r` stops at the
ELF object.

## 32-bit OS/2

`i386-pc-os2` compiles to ELF objects and links them into an LX file with
lld (`omf-ld --format=lx`). `-mwindows` marks a Presentation Manager program, and
`-shared` makes a DLL. `__thread` and `thread_local` variables use
emulated TLS (`__emutls_get_address`, in the C library), and C++
exceptions use SjLj function contexts, since an LX program keeps no
`.eh_frame` for a table-driven unwinder. On an 80386, which has no
`CMPXCHG` or `XADD`, atomics go through the `__sync_*` functions of the
builtins library, which yield to the other threads with `DosSleep` while
they wait.

## Windows

The Windows targets are upstream's MinGW ones, with the Windows version
in the triple: `i386-pc-windows4.0-gnu` is Windows 95 and NT 4.0,
`i586-pc-windows5.1-gnu` is XP. From the version, clang:

- targets the CPU of the arch name (`i386`, `i486`, `i586`, `i686`)
  instead of a Pentium 4, so there is no SSE on systems that do not save
  its registers;
- writes that subsystem and OS version into the program, since Windows 9x
  refuses programs that ask for 5.0 or later;
- gives NT 3.x a writable import table, and uses emulated TLS before
  Vista.

libc++, libc++abi and libunwind build for Windows 95 to XP, against
`msvcrt.dll`, `crtdll.dll` or picolibc. On i686 MinGW and Cygwin, C++
empty classes are passed on the stack, as GCC does.

## Windows CE

The OS part of the triple is `wince`, with the Windows CE version:
`armv4t-pc-wince5.0-gnu` is Windows CE 5.0 on ARMv4T (ARMV4I). The
default version is 5.0. The version sets `_WIN32_WCE` and `UNDER_CE`, and
the subsystem version of the program. For these targets, clang:

- uses the Windows CE ARM ABI: the LLVM APCS (`apcs-gnu`) with 4-byte
  alignment for 64-bit arguments, soft-float arguments, and a hidden
  pointer for all returned structures. In structures, `double` and
  `long long` have 8-byte alignment;
- makes ARM code by default, with `IMAGE_FILE_MACHINE_ARM` (0x1C0)
  objects. Calls use `IMAGE_REL_ARM_BRANCH24`. A call to a `dllimport`
  function loads the address from the import slot, because ARMv4 and
  ARMv5 have no `MOVW` and `MOVT`;
- links with lld (`-m arm_wince_pe`), with subsystem `windowsce`, image
  base 0x10000 and `-lcoredll`. lld makes ARM import thunks
  (`ldr ip, [pc]`, `ldr pc, [ip]`);
- uses emulated TLS and SjLj exceptions;
- on ARMv4 and ARMv5, calls the 32-bit `__sync_*` routines for atomic
  operations. The wince-sdk runtime supplies them.

`llvm-dlltool -m arm-wince` makes the import libraries. On x86, Windows
CE uses `__cdecl` for `WINAPI`; the wince-sdk headers do this.

On MIPS (`mipsel-pc-wince5.0-gnu`), Windows CE uses the o32 ABI of
Windows NT on MIPS and `IMAGE_FILE_MACHINE_R4000` objects. The
differences from Windows NT are:

- the default is MIPSII with software floating point. Use
  `-mhard-float` for a device with an FPU (`_MIPS_FP_`), and
  `-march=mips4` for MIPSIV;
- clang defines `MIPS`, `_MIPS_`, `_M_MRX000` and `MIPSII` or `MIPSIV`;
- there is no `.pdata` function table, because CE uses SjLj exceptions.

`llvm-dlltool -m r4000` makes the MIPS import libraries.

On SuperH (`sh3-pc-wince5.0-gnu` and `sh4-pc-wince5.0-gnu`), Windows CE
uses the Microsoft SuperH ABI and `IMAGE_FILE_MACHINE_SH3` or
`IMAGE_FILE_MACHINE_SH4` objects. The SuperH back end is experimental.
See [Windows CE on SuperH](superh-wince.md).

## AmigaOS and Atari TOS

Both link m68k ELF objects with `ld.lld --emit-relocs` and convert the
result: `llvm-elf2hunk` writes an AmigaOS Hunk executable that
`LoadSeg()` loads, and `llvm-elf2tos` a TOS program that `Pexec()` loads.
Code is for the 68000 unless `-mcpu=` says otherwise. The Atari ABI is
that of gcc's `m68k-atari-mint`: `int` is 32 bits and everything of two
bytes or more is aligned to 2.
Both have libc++, libc++abi and libunwind in the sysroot, with C++
exceptions and RTTI on by default. Refer to [68k](m68k.md).

## OS-9/68K and the Philips CD-i

`m68k-cdi` (also `m68k-cdrtos`) and `m68k-os9` link m68k ELF objects with
`ld.lld --emit-relocs` and the `os9.ld` script. Then `llvm-elf2os9`
writes an OS-9 program module. The code is position independent and
reentrant. Calls are PC-relative, and lld adds a thunk for a function
that is more than 32K away. Constant data uses PC-relative addresses
with a 32-bit offset. Global data uses 16-bit offsets from `a6`, which
the kernel sets to the data area plus 0x8000. Thus the frame pointer is
`a5`, and the data area can be 64K at most. The ABI is that of gcc for
the other 68k targets.

## Classic Mac OS

`m68k-apple-macos` and `powerpc-apple-macos9` use the headers and
libraries of a sysroot: `--sysroot`, or else `<bin>/../sysroots/macos-classic`
(the sysroot of mac-sdk, where the install script puts it), or else
`<bin>/../<arch>-apple-macos` (the layout of Retro68). In the mac-sdk
sysroot, clang finds the Toolbox headers, picolibc, and libc++ (or
libstdc++ with `-stdlib=libstdc++`). The driver links with `<triple>-ld`,
as Retro68's toolchain provides it. With the mac-sdk sysroot, link with
its `macapp.py`. On 68k, `pascal`
functions use the Pascal calling convention, and Toolbox calls compile to
their trap words with `__attribute__((raw_inline(...)))`.

## Mac OS X on PowerPC

The fork restores 32-bit PowerPC Darwin code generation, which upstream
LLVM dropped, and links programs the way Mac OS X 10.0 needs.

## SGI IRIX

`mips-sgi-irix` compiles for the o32 ABI and `mips64-sgi-irix` for the
64-bit ABI, or for n32 with `-mabi=n32`. The default CPU is MIPS II for
o32 (`-march=mips1` for an R3000 under IRIX 5) and MIPS III for n32 and 64.
Code is PIC by default, as with SGI's compilers, and objects have no
`.MIPS.abiflags` section, which IRIX's tools predate. clang defines what
the IRIX headers expect: `__sgi`, `_SGI_SOURCE` (outside strict ANSI
modes), `_SYSTYPE_SVR4`, `_LANGUAGE_C`, `_MIPS_SIM`, and `_MIPS_ISA` as
`_MIPS_ISA_MIPS1` to `_MIPS_ISA_MIPS4`.

The sysroot (by default `mips-sgi-irix/` next to `bin/`) is laid out like
an IRIX system: `usr/include`, and `usr/lib`, `usr/lib32` or `usr/lib64`
for o32, n32 and 64. Programs are linked with lld at SGI's addresses
(0x400000 for o32, 0x10000000 for n32 and 64), with `crt1.o`, `-lc`,
the builtins and `crtn.o` if the sysroot has one. They link dynamically
against `/usr/lib/rld` (or `lib32`, `lib64`) unless `-static` is given.

- With picolibc's IRIX layer, `-static` programs need no SGI files.
- Linking against IRIX's own `libc.so.1` needs a sysroot made from IRIX
  media, and is not tested yet.
- `long double` is IEEE quad on n32 and 64, where SGI's compilers use a
  pair of doubles, so `long double` data and calls don't match MIPSpro
  code yet.

## SCO UnixWare and OpenServer

`i386-pc-sco` compiles for SCO UnixWare (2 and later) and OpenServer (5
and later) on 32-bit x86, with the SVR4 i386 ABI. The default CPU is the
i386, or the CPU of the arch name (`i486-pc-sco`, `i586-pc-sco`,
`i686-pc-sco`), with x87 floating point: these systems don't save SSE
registers before UnixWare 7.1.3 and OpenServer 5.0.7. `wchar_t` is
`long`. clang defines `__unix__`, `__svr4__`, `__SVR4`, `__SCO__`,
`_M_UNIX` and `_M_I386`, and `unix`, `M_UNIX` and `M_I386` outside strict
ANSI modes, as SCO's compilers did.

The sysroot (by default `i386-pc-sco/` next to `bin/`) has `usr/include`
and `usr/lib`. Programs are static ELF executables linked with lld at
0x8048000, where SVR4 linkers put them, with `crt1.o`, `-lc` and the
builtins, and without a build ID, `PT_GNU_RELRO` or `PT_GNU_STACK`. SCO's
own shared libraries are not used; picolibc's SCO layer makes the system
calls.

## IBM AIX PS/2

`i386-ibm-aixps2` compiles for IBM AIX PS/2 (1.1 to 1.3, a System V
Release 3 kernel from Locus with BSD additions) on 32-bit x86. It is not
AIX in LLVM's sense (`isOSAIX()`): nothing of the RS/6000 AIX ABI
applies. The default CPU is the i386, or the CPU of the arch name
(`i486-ibm-aixps2`), with x87 floating point. `wchar_t` is
`unsigned long`. clang defines `__unix__`, `_AIX`, `_I386`, `_U386` and
`__AIXPS2__`, and `unix`, `AIX` and `ps2` outside strict ANSI modes, as
IBM's `cc` did.

The sysroot (by default `i386-ibm-aixps2/` next to `bin/`) has
`usr/include` and `usr/lib`. Programs are linked with lld into a static
ELF file, with `crt1.o`, `-lc` and the builtins and the layout of the
sysroot's `aixps2.ld`, and `llvm-elf2coff` writes the COFF program (magic
0x175). The text starts at 0x100d0, 64K above where AIX PS/2's `ld`
puts it (Linux, where the programs are tested, maps nothing lower on most
distributions), and the data at 0x400000 plus the text's end modulo 4K. IBM's
own (shared) libraries are not used; picolibc's AIX PS/2 layer makes the
system calls.

## MOS 6502

`mos` uses the MOS backend of [llvm-mos](https://llvm-mos.org). The
[mos-sdk](https://github.com/clang-retro/mos-sdk) has a
`mos-PLATFORM-clang` driver and a `mos-PLATFORM.cfg` file for each
platform. The `.cfg` file gives the include and library directories and
the platform's flags. The driver links with lld, `crt0.o` first, then the
C++ libraries, `-lcrt` and `-lc`, with the platform's `link.ld`.

For C++, clang uses `-fno-exceptions` by default: the 6502 has no
unwinder. clang++ links `-lc++ -lc++abi`. The SDK's `.cfg` files give the
libc++ headers with `-stdlib++-isystem` and the C headers with
`-idirafter`. With `--sysroot`, the driver uses `SYSROOT/include/c++/v1`
and `SYSROOT/include`.

The backend has these additions for libc++:

- Atomic operations of 1 to 8 bytes. A load or store of one byte is one
  instruction. Other operations disable the interrupts while they run
  (`php`, `sei`, then `plp`). clang gives 64 bits as the largest inline
  atomic size, and does not warn about the alignment.
- A `musttail` call is a jump after the epilogue when all arguments are
  in zero-page registers. Thus a symmetric transfer between coroutines
  uses no stack.
- `mulh` of 64 bits uses four 32-bit multiplications.

libc++ has changes for small targets (`_LIBCPP_SMALL_TARGET`: the 8086
and the 6502). For example, floating-point values go to text with exact
big-integer arithmetic in place of the Ryu tables. Refer to the mos-sdk's
[C++ page](https://github.com/clang-retro/mos-sdk/blob/main/docs/cxx.md).

## NeXTSTEP and OPENSTEP

`m68k-next-nextstep3` and `i386-next-nextstep3` compile for NeXTSTEP 3
and OPENSTEP 4 (`openstep` is a second name for the same OS) on the 68k
and the i386. Objects are Mach-O. The default CPUs are the 68030 (use
`-mcpu=68040` for the 68040 subtype) and the i486. `-arch m68k` and
`-arch i386` select the processor, as in NeXT's `cc`. Code is static and
not position-independent: `-fPIC` has no effect. On the 68k, data aligns
to 2 bytes, structures return in `a1`, and `float` and `double` use
software floating point. clang defines `NeXT`, `__NeXT__`, `__MACH__`,
`__NEXTSTEP__` (the major version, by default 3), `__ARCHITECTURE__`
and `__BIG_ENDIAN__` or `__LITTLE_ENDIAN__`. Objective-C uses NeXT's
fragile run time (`-fobjc-runtime=macosx-fragile-10.0`). A constant
string (`@"..."`) is an object of the class `NXConstantString`
(`-fconstant-string-class=NXConstantString -fno-constant-cfstrings`).
An option on the command line changes these defaults.

The sysroot (by default `m68k-next-nextstep/` or `i386-next-nextstep/`
next to `bin/`) has `usr/include` and `usr/lib`. Programs are linked
with `ld_classic -arch <arch> -static -e start`, with `crt0.o`, `-lc`
and the builtins. Weak definitions go in coalesced sections, and static
constructors and destructors in `__TEXT,__constructor` and
`__TEXT,__destructor`, because `ld_classic` accepts nothing else in a
static program. `llvm-ar` writes the index of a 68k archive in
big-endian byte order, as `ld_classic` expects. NeXT's shared libraries
are not used; picolibc's NeXTSTEP layer makes the BSD system calls
(`trap #4` on the 68k, `lcall $0x2b,$0` on the i386).

C++ uses libc++, libc++abi and libunwind from the sysroot. `clang++`
adds `usr/include/c++/v1` and links `-lc++`, one archive that holds the
three libraries, because `ld_classic` reads each archive one time, in
order. C++ exceptions use DWARF unwind tables. `__TEXT,__eh_frame` is a
regular section on NeXTSTEP, not a coalesced one, and the personality,
LSDA, type information and FDE pointers are absolute, so `ld_classic`
links them as it links other data. libunwind finds the section in the
program's Mach-O header (`_mh_execute_header`).

Thread-local variables use emulated TLS (`__emutls_get_address`, in
compiler-rt's builtins), because NeXTSTEP has no thread-local storage.
On the 68020 and later, atomic operations on 1, 2 and 4 bytes are
lock-free (`cas`); on the 68000 and 68010 they call the `__atomic_*`
functions. The 68k NeXTSTEP target does not use
`.subsections_via_symbols`, so the Mach-O writer keeps the relocation of
each branch to a weak definition: `ld_classic` can take that definition
from another object.
