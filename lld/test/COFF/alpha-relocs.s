# REQUIRES: alpha
## Windows NT on DEC Alpha: check the REFHI relocation with the carry
## adjustment and the PAIR displacement, REFLO, BRADDR to a local function
## and to the import thunk, HINT, REFLONG, REFQUAD and REFLONGNB. Also
## check the import thunk and the base relocations: HIGHADJ (two slots) for
## REFHI and the thunk, and HIGHLOW for REFLONG and REFQUAD.

# RUN: split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=alpha-pc-windows-gnu main.s -o main.obj
# RUN: llvm-lib -machine:alpha -def:foo.def -out:foo.lib
# RUN: lld-link -machine:alpha -subsystem:console,4.0 -entry:start \
# RUN:   -out:main.exe main.obj foo.lib
# RUN: llvm-readobj --file-headers main.exe | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -d --no-show-raw-insn main.exe | FileCheck %s --check-prefix=DISASM
# RUN: llvm-objdump -s -j .data main.exe | FileCheck %s --check-prefix=DATA
# RUN: llvm-objdump -s -j .reloc main.exe | FileCheck %s --check-prefix=RELOC
# RUN: llvm-readobj --coff-basereloc main.exe | FileCheck %s --check-prefix=BASEREL

## Windows NT on Alpha uses 32-bit addresses, so the image is PE32.
# HDR: Machine: IMAGE_FILE_MACHINE_ALPHA (0x184)
# HDR: Magic: 0x10B

## .data starts at 0x403000, so far is at 0x40affc. Its low half 0xaffc
## has bit 15 set, so the high half is 0x41 (65).
# DISASM:      <.text>:
# DISASM-NEXT: 401000: ldah t0, 65(zero)
# DISASM-NEXT: 401004: ldl t1, -20484(t0)
## far+0x8010 = 0x41300c: the PAIR displacement gives the low half.
# DISASM-NEXT: 401008: ldah t0, 65(zero)
# DISASM-NEXT: 40100c: lda t0, 12300(t0)
# DISASM-NEXT: 401010: bsr ra, 0x401024
# DISASM-NEXT: 401014: jsr ra, (t12), 0
# DISASM-NEXT: 401018: bsr ra, 0x401020
# DISASM-NEXT: 40101c: ret
# DISASM-NEXT: 401020: ret
## The import thunk loads the IAT entry of func (0x402030) into t12 and
## jumps to it.
# DISASM-NEXT: 401024: ldah t12, 64(zero)
# DISASM-NEXT: 401028: ldl t12, 8240(t12)
# DISASM-NEXT: 40102c: jmp zero, (t12), 0

## REFLONG and REFQUAD to far, then REFLONGNB to start.
# DATA: 403000 fcaf4000 fcaf4000 00000000 00100000

## Each HIGHADJ entry has a second slot with the low half of the address:
## 0xaffc, 0x300c and 0x2030.
# RELOC:      Contents of section .reloc:
# RELOC-NEXT: 40b000 00100000 14000000 0040fcaf 08400c30
# RELOC-NEXT: 40b010 24403020 00300000 0c000000 00300430

# BASEREL:      Type: HIGHADJ
# BASEREL-NEXT: Address: 0x1000
# BASEREL:      Type: HIGHADJ
# BASEREL-NEXT: Address: 0x1008
# BASEREL:      Type: HIGHADJ
# BASEREL-NEXT: Address: 0x1024
# BASEREL:      Type: HIGHLOW
# BASEREL-NEXT: Address: 0x3000
# BASEREL:      Type: HIGHLOW
# BASEREL-NEXT: Address: 0x3004

## A branch that is out of the 21-bit word range is an error.
# RUN: llvm-mc -filetype=obj -triple=alpha-pc-windows-gnu far.s -o far.obj
# RUN: not lld-link -machine:alpha -subsystem:console,4.0 -entry:start \
# RUN:   -out:far.exe far.obj 2>&1 | FileCheck %s --check-prefix=RANGE
# RANGE: error: Alpha branch target is out of range

#--- foo.def
LIBRARY foo.dll
EXPORTS
func

#--- main.s
	.text
	.globl	start
start:
	ldah	t0, %hi(far)(zero)
	ldl	t1, %lo(far)(t0)
	ldah	t0, %hi(far+0x8010)(zero)
	lda	t0, %lo(far+0x8010)(t0)
	bsr	ra, func
	jsr	ra, (t12), func
	bsr	ra, helper
	ret
helper:
	ret

	.data
	.long	far
	.quad	far
	.rva	start
	.space	0x7fec
far:
	.long	0

#--- far.s
	.text
	.globl	start
start:
	bsr	ra, target
	ret

	.section .text$z,"xr"
	.space	0x400000
target:
	ret
