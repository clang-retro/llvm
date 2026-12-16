# REQUIRES: m68k
## With --gc-sections, .debug_frame goes through the synthetic
## DebugFrameSection, which drops the FDEs of discarded functions.
## With --emit-relocs, the orphan placement of .rela.debug_frame must use that
## synthetic section, and must not add the .debug_frame input section to an
## output section. As for .rela.eh_frame, --gc-sections discards
## .rela.debug_frame.

# RUN: llvm-mc -filetype=obj -triple=m68k %s -o %t.o
# RUN: ld.lld --gc-sections --emit-relocs -e _start %t.o -o %t
# RUN: llvm-readobj -S %t | FileCheck %s --check-prefix=SEC
# RUN: llvm-dwarfdump --debug-frame %t | FileCheck %s --check-prefix=FRAME

# SEC:     Name: .debug_frame
# SEC-NOT: Name: .rela.debug_frame

## The FDE of the discarded function `dead` is dropped.
# FRAME:     CIE
# FRAME:     FDE
# FRAME-NOT: FDE

  .cfi_sections .debug_frame

  .section .text._start,"ax",@progbits
  .globl _start
_start:
  .cfi_startproc
  rts
  .cfi_endproc

  .section .text.dead,"ax",@progbits
  .globl dead
dead:
  .cfi_startproc
  rts
  .cfi_endproc
