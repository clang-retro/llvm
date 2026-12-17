# REQUIRES: mips
## Windows NT on MIPS: lld sorts the five-word .pdata entries by
## BeginAddress, sets the exception directory, and writes HIGHLOW base
## relocations for the address fields.

# RUN: llvm-mc -triple=mipsel-windows-gnu -filetype=obj %s -o %t.obj
# RUN: lld-link -entry:main -subsystem:console -base:0x400000 %t.obj -out:%t.exe
# RUN: llvm-readobj --file-headers --coff-basereloc %t.exe | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -s -j .pdata %t.exe | FileCheck %s --check-prefix=DATA

## The sort moves the entries but not their base relocations. lld warns when
## the entries do not have their relocations on the same fields.
# RUN: llvm-mc -triple=mipsel-windows-gnu -filetype=obj -defsym=MIXED=1 %s -o %t2.obj
# RUN: lld-link -entry:main -subsystem:console %t2.obj -out:%t2.exe 2>&1 \
# RUN:   | FileCheck %s --check-prefix=WARN
# RUN: lld-link -entry:main -subsystem:console -fixed %t2.obj -out:%t3.exe 2>&1 \
# RUN:   | count 0

# WARN: warning: the .pdata entries of {{.*}}.obj do not all have relocations on the same fields

# HDR:      ExceptionTableRVA: 0x2000
# HDR-NEXT: ExceptionTableSize: 0x28
# HDR:      BaseReloc [
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x2000
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x2004
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x2010
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x2014
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x2018
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x2024
# HDR-NEXT:   }

## main (0x401000) is first in .text, but its entry is second in the input.
# DATA:      Contents of section .pdata:
# DATA-NEXT:  402000 00104000 10104000 00000000 00000000
# DATA-NEXT:  402010 08104000 10104000 18104000 00000000
# DATA-NEXT:  402020 00000000 10104000

  .text
  .set noreorder
  .globl main
main:
  addiu $sp, $sp, -8
  sw $ra, 4($sp)
main_prolog_end:
  jr $ra
  addiu $sp, $sp, 8
main_end:

  .globl leaf
leaf:
leaf_prolog_end:
  jr $ra
  nop
leaf_end:

  .section .pdata,"dr"
.ifdef MIXED
  .long leaf, leaf_end, main, 0, leaf_prolog_end
.else
  .long leaf, leaf_end, 0, 0, leaf_prolog_end
.endif
  .long main, main_end, 0, 0, main_prolog_end
