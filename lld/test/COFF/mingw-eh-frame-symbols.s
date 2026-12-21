# REQUIRES: x86
# RUN: split-file %s %t.dir && cd %t.dir

## For MinGW, __eh_frame_start and __eh_frame_end are the bounds of the
## .eh_frame section, for libunwind on a Windows target that has no module
## list at run time (the original Xbox, Windows CE). __eh_frame_hdr_start
## and __eh_frame_hdr_end are 0: there is no .eh_frame_hdr index. The
## .eh_frame parts of all of the objects are in the one section. The output
## section name is cut to 8 characters.

# RUN: llvm-mc -triple=i686-windows-gnu -filetype=obj -o main.obj main.s
# RUN: llvm-mc -triple=i686-windows-gnu -filetype=obj -o other.obj other.s
# RUN: lld-link -lldmingw -entry:main main.obj other.obj -out:eh.exe -base:0x400000
# RUN: llvm-objdump -s -h eh.exe | FileCheck %s

## Without a .eh_frame section, all of the symbols are 0.
# RUN: llvm-mc -triple=i686-windows-gnu -filetype=obj -o noeh.obj noeh.s
# RUN: lld-link -lldmingw -entry:main noeh.obj -out:noeh.exe
# RUN: llvm-objdump -s noeh.exe | FileCheck --check-prefix=NOEH %s

## The symbols are only for MinGW.
# RUN: not lld-link -entry:main noeh.obj -out:msvc.exe 2>&1 \
# RUN:   | FileCheck --check-prefix=MSVC %s

# CHECK:      .eh_fram 00000010 00403000
# CHECK:      Contents of section .eh_fram:
# CHECK-NEXT: 403000 01000000 02000000 03000000 04000000
## __eh_frame_start, __eh_frame_end, __eh_frame_hdr_start, __eh_frame_hdr_end
# CHECK:      Contents of section .test:
# CHECK-NEXT: 404000 00304000 10304000 00000000 00000000

# NOEH:      Contents of section .test:
# NOEH-NEXT: {{.*}} 00000000 00000000 00000000 00000000

# MSVC: undefined symbol: ___eh_frame_start

#--- main.s
.globl _main
_main:
  ret

.section .eh_frame,"dr"
  .long 1, 2

.section .test,"dr"
  .long ___eh_frame_start
  .long ___eh_frame_end
  .long ___eh_frame_hdr_start
  .long ___eh_frame_hdr_end

#--- other.s
.section .eh_frame,"dr"
  .long 3, 4

#--- noeh.s
.globl _main
_main:
  ret

.section .test,"dr"
  .long ___eh_frame_start
  .long ___eh_frame_end
  .long ___eh_frame_hdr_start
  .long ___eh_frame_hdr_end
