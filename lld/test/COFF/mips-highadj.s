# REQUIRES: mips
## Check the MIPS REFHI relocation with the carry adjustment and the PAIR
## displacement, the MIPS import thunk, and the base relocations for MIPS:
## HIGHLOW for REFWORD, HIGHADJ (two slots) for REFHI and the import thunk,
## and MIPS_JMPADDR for JMPADDR.

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=mipsel-windows main.s -o main.obj
# RUN: llvm-lib -machine:mips -def:foo.def -out:foo.lib
# RUN: lld-link -machine:mips -subsystem:console,4.0 -entry:start \
# RUN:   -out:main.exe main.obj foo.lib
# RUN: llvm-objdump -d --no-show-raw-insn main.exe | FileCheck %s --check-prefix=DISASM
# RUN: llvm-objdump -s -j .data main.exe | FileCheck %s --check-prefix=DATA
# RUN: llvm-objdump -s -j .reloc main.exe | FileCheck %s --check-prefix=RELOC
# RUN: llvm-readobj --coff-basereloc main.exe | FileCheck %s --check-prefix=BASEREL

## .data starts at 0x403000, so far is at 0x40b000. Its low half 0xb000
## has bit 15 set, so the high half is 0x41 (0x410000 - 0x5000).
# DISASM:      <.text>:
# DISASM-NEXT: 401000: lui $1, 0x41
# DISASM-NEXT: 401004: lw $2, -0x5000($1)
## far+0x8010 = 0x413010: the PAIR displacement gives the low half.
# DISASM-NEXT: 401008: lui $1, 0x41
# DISASM-NEXT: 40100c: addiu $1, $1, 0x3010
# DISASM-NEXT: 401010: jal 0x401020
# DISASM-NEXT: 401014: nop
# DISASM-NEXT: 401018: jr $ra
# DISASM-NEXT: 40101c: nop
## The import thunk loads the IAT entry of func (0x402030) and jumps to it.
# DISASM-NEXT: 401020: lui $8, 0x40
# DISASM-NEXT: 401024: lw $8, 0x2030($8)
# DISASM-NEXT: 401028: jr $8
# DISASM-NEXT: 40102c: nop

## The REFWORD to far.
# DATA: 403000 00b04000

## Each HIGHADJ entry has a second slot with the low half of the address:
## 0xb000, 0x3010 and 0x2030.
# RELOC:      Contents of section .reloc:
# RELOC-NEXT: 40c000 00100000 18000000 004000b0 08401030
# RELOC-NEXT: 40c010 10502040 30200000 00300000 0c000000

# BASEREL:      Type: HIGHADJ
# BASEREL-NEXT: Address: 0x1000
# BASEREL:      Type: HIGHADJ
# BASEREL-NEXT: Address: 0x1008
# BASEREL:      Type: MIPS_JMPADDR
# BASEREL-NEXT: Address: 0x1010
# BASEREL:      Type: HIGHADJ
# BASEREL-NEXT: Address: 0x1020
# BASEREL:      Type: HIGHLOW
# BASEREL-NEXT: Address: 0x3000

#--- foo.def
LIBRARY foo.dll
EXPORTS
func

#--- main.s
.text
.globl start
start:
  .set noreorder
  .set noat
  lui $1, %hi(far)
  lw $2, %lo(far)($1)
  lui $1, %hi(far+0x8010)
  addiu $1, $1, %lo(far+0x8010)
  jal func
  nop
  jr $ra
  nop

.data
.long far
.space 0x7ffc
far:
.long 0
