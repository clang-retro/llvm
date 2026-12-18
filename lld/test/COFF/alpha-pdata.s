# REQUIRES: alpha
## Windows NT on DEC Alpha: lld sorts the five-word .pdata entries by
## BeginAddress and writes HIGHLOW base relocations for the address fields.

# RUN: llvm-mc -triple=alpha-pc-windows-gnu -filetype=obj %s -o %t.obj
# RUN: lld-link -machine:alpha -entry:start -subsystem:console,4.0 %t.obj -out:%t.exe
# RUN: llvm-readobj --file-headers --coff-basereloc %t.exe | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -s -j .pdata %t.exe | FileCheck %s --check-prefix=DATA

# HDR:      ExceptionTableRVA: 0x4000
# HDR-NEXT: ExceptionTableSize: 0x28
# HDR:      BaseReloc [
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x4000
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x4004
# HDR-NEXT:   }
# HDR-NEXT:   Entry {
# HDR-NEXT:     Type: HIGHLOW
# HDR-NEXT:     Address: 0x4010

## The entry of start (0x402000) comes first after the sort.
# DATA:      404000 00204000 08204000 00000000 00000000
# DATA-NEXT: 404010 00204000 08204000 0c204000 00000000
# DATA-NEXT: 404020 00000000 08204000

	.text
	.globl	start
start:
	bsr	ra, second
	ret
second:
	ret

	.section .pdata,"dr"
	.long	second, second+4, 0, 0, second
	.long	start, start+8, 0, 0, start
