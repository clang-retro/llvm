# REQUIRES: alpha
## Windows NT on DEC Alpha: lld sorts the five-word .pdata entries by
## BeginAddress and writes HIGHLOW base relocations for the address fields.

# RUN: llvm-mc -triple=alpha-pc-windows-gnu -filetype=obj %s -o %t.obj
# RUN: lld-link -machine:alpha -entry:start -subsystem:console,4.0 %t.obj -out:%t.exe
# RUN: llvm-readobj --file-headers --coff-basereloc %t.exe | FileCheck %s --check-prefix=HDR
# RUN: llvm-objdump -s -j .pdata %t.exe | FileCheck %s --check-prefix=DATA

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

## The entry of start (0x401000) comes first after the sort.
# DATA:      402000 00104000 08104000 00000000 00000000
# DATA-NEXT: 402010 00104000 08104000 0c104000 00000000
# DATA-NEXT: 402020 00000000 08104000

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
