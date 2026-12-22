# Tools

## llvm-elf2hunk

Turns an m68k ELF executable, linked with `--emit-relocs`, into an
AmigaOS Hunk executable that `LoadSeg()` can load. Each run of allocated
sections of the same kind (code, data or bss, in chip or any memory)
becomes one hunk, and each 32-bit absolute relocation becomes a
`HUNK_RELOC32` entry. The program starts at the first byte of the first
hunk. clang's `m68k-amigaos` driver runs it after linking.

## llvm-elf2coff

Turns a static i386 ELF executable into a demand-paged (`ZMAGIC`) System
V Release 3 COFF executable, with the `.text`, `.data` and `.bss`
sections and, with `--symbols`, a COFF symbol table. `--magic=aixps2`
gives the IBM AIX PS/2 magic (0x175), and the default, `--magic=i386`,
the System V one (0x14c). The sections keep the addresses they were
linked at: the kernel pages each in from its file offset, so the text has
to start past the headers in a page (0xd0 bytes in, or more) and the data
at an address that matches its offset in the file modulo 4K. clang's
`i386-ibm-aixps2` driver runs it after linking, with a linker script that
puts them there.

## llvm-elf2tos

Turns an m68k ELF executable, linked with `--emit-relocs`, into an Atari
TOS program (`.PRG`, `.TOS`, `.TTP` or `.ACC`) that GEMDOS `Pexec()` can
load. The text, data and bss keep the layout they were linked with, and
each 32-bit absolute relocation becomes an entry in the fixup table.
clang's `m68k-atari-tos` driver runs it after linking.

## llvm-elf2os9

Changes an m68k ELF program, linked with `--emit-relocs`, into an OS-9/68K
program module for CD-RTOS (the Philips CD-i) or OS-9. The sections at
0x10000000 and above go into the module. The sections below it go into
the data area. Each 32-bit pointer in the initialized data becomes an
initialized reference, which the kernel adjusts when the program starts.
The tool writes the header parity and the module CRC. clang's `m68k-cdi`
and `m68k-os9` drivers run it after linking.

## llvm-exe2cmd

Turns a DOS program into a CP/M-86 command file (`.CMD`). A `.COM` file
becomes an 8080-model program: one group with `CS = DS = ES`, the base
page at offset 0 and the program at `100h`. An MZ `.EXE` file becomes a
small-model program: a code group and a data group whose first 256 bytes
are the base page. The CP/M-86 startup code begins with a short jump
over `"CP/M"` and a word: in a `.COM` file the word is the end of the
memory the program needs, and in an `.EXE` file it is the data group's
paragraph, the one segment relocation allowed. `-max=N` is the most
paragraphs (decimal) the data group may be given (default 4096, 64 KiB),
and `-v` prints the groups. clang's `i8086-unknown-cpm` driver runs it
after linking, with JWlink or with lld (`-fuse-ld=lld`).

## omf-ld

The lld linker for DOS, Windows and OS/2. It links:

- OMF objects into an MZ executable, a `.COM` file or an NE file.
- i386 ELF objects into an LE or LX file.
- i386 COFF objects into a Windows VxD.

See [DOS, Windows and OS/2 programs with lld](omf-lld.md).

## llvm-rc and llvm-windres for 16-bit Windows

`llvm-rc -win16` (or `llvm-windres --target=i8086-pc-win16`) compiles a
resource script to a 16-bit `.res` file: menus, dialogs, string tables,
accelerators, icons, cursors, bitmaps, version information and raw data,
with Windows 1.x and 2.x formats where they differ. Give the `.res` file
to clang with the objects and the linker puts the resources in the NE
file.

## The OMF writer

The MC layer writes OMF objects for the 8086: COMDATs for sections of
their own (so unused functions and data are dropped), several code
segments for a module whose far code is over 64 KiB, far calls as one
far-pointer fixup, and hashed names over 255 bytes.
