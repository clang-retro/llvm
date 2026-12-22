# An OS/2 LX DLL from an i386 ELF object and 16-bit OMF code in an
# archive, with Watcom directives:
#  - Exports from the object's .drectve section and from an export
#    directive.
#  - Imports by ordinal and by name: a call is a self-relative fixup, an
#    address a 32-bit offset fixup.
#  - The 16-bit code is in object 1 (alias16), before the 32-bit code. Its
#    far calls to 16-bit DLL functions are 16:16 import fixups.
#  - A DLL gets internal fixups, as the loader can put it anywhere.

# RUN: llvm-mc -triple=i386-pc-os2 -filetype=obj %s -o %t.o
# RUN: llvm-mc -triple=i8086-pc-os2 -filetype=obj %S/Inputs/stub16.s -o %t.stub16.obj
# RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
# RUN: llvm-ar rc lib.a %t.stub16.obj
# RUN: echo 'format os2 lx dll initinstance terminstance' > dll.lnk
# RUN: echo 'segment type data nonshared' >> dll.lnk
# RUN: echo 'option description '"'"'My DLL'"'" >> dll.lnk
# RUN: echo 'export HIDDEN.7=hidden_impl' >> dll.lnk
# RUN: echo 'import DosWrite DOSCALLS.282' >> dll.lnk
# RUN: echo 'import DosExit DOSCALLS.DosExit' >> dll.lnk
# RUN: echo 'import VIO16WRT VIOCALLS.19, VIO16UNUSED VIOCALLS.99' >> dll.lnk
# RUN: omf-ld -o MYDLL.DLL %t.o lib.a @dll.lnk
# RUN: %python %S/Inputs/lxdump.py MYDLL.DLL --data | FileCheck %s

# CHECK:      LX stub=128 cpu=2 os=1 flags=40008014
# CHECK-NEXT: pages=3 pagesize=4096 shift=0
# CHECK-NEXT: EIP=0:0 ESP=0:0 autodata=3 heap=0x0 stack=0x0
# CHECK-NEXT: objects=3 imports=2 preload=0 resources=0
# CHECK-NEXT: object 1: size=0xc base=0x10000 pages=1 read exec alias16
# CHECK-NEXT:   page 1: file=0x240 size=0xc flags=0
# CHECK-NEXT:     far16 at 001 -> import VIOCALLS.19
# CHECK-NEXT:     far16 at 007 -> import VIOCALLS.99
# CHECK-NEXT:     0000: 9a 00 00 00 00 cb 9a 00 00 00 00 cb
# CHECK-NEXT: object 2: size=0x16 base=0x20000 pages=1 read exec big
# CHECK-NEXT:   page 2: file=0x24c size=0x16 flags=0
# CHECK-NEXT:     rel32 at 001 -> import DOSCALLS.282
# CHECK-NEXT:     offset32 at 006 -> import DOSCALLS.@1
# CHECK-NEXT:     offset32 at 00b -> obj 3:0
# CHECK-NEXT:     rel32 at 010 -> obj 1:0
# CHECK:      object 3: size=0x8 base=0x30000 pages=1 read write big
# CHECK-NEXT:   page 3: file=0x262 size=0x8 flags=0
# CHECK-NEXT:     offset32 at 000 -> obj 2:0
# CHECK-NEXT:     offset32 at 004 -> obj 1:0
# CHECK-NEXT:     0000: 00 00 02 00 00 00 01 00
# CHECK-NEXT: entry 1: 2:0 flags=01
# CHECK-NEXT: entry 2: 3:0 flags=01
# CHECK-NEXT: entry 7: 2:15 flags=01
# CHECK-NEXT: resident 0: MYDLL
# CHECK-NEXT: resident 1: DllFunc
# CHECK-NEXT: resident 2: counter
# CHECK-NEXT: nonresident 0: My DLL
# CHECK-NEXT: nonresident 7: HIDDEN
# CHECK-NEXT: module 1: DOSCALLS
# CHECK-NEXT: module 2: VIOCALLS

# A program gets no internal fixups: the loader puts it at its base. The
# data object of a DLL is shared without "nonshared".
# RUN: omf-ld --format=lx --app-type=pm --entry=DllFunc -o PROG.EXE %t.o lib.a \
# RUN:   --import=DosWrite=DOSCALLS.282 --import=DosExit=DOSCALLS.DosExit \
# RUN:   --import=VIO16WRT=VIOCALLS.19 --import=VIO16UNUSED=VIOCALLS.99
# RUN: %python %S/Inputs/lxdump.py PROG.EXE --fixups | FileCheck %s --check-prefix=EXE
# EXE:      LX stub=128 cpu=2 os=1 flags=00000300
# EXE:      EIP=2:0 ESP=3:8 autodata=3
# EXE:      object 2:
# EXE-NEXT:   page 2:
# EXE-NEXT:     rel32 at 001 -> import DOSCALLS.282
# EXE-NEXT:     offset32 at 006 -> import DOSCALLS.@1
# EXE-NEXT: object 3:
# EXE-NEXT:   page 3:
# EXE-NEXT: entry 1:

	.text
	.globl	DllFunc
DllFunc:
	call	DosWrite
	movl	$DosExit, %eax
	movl	counter, %eax
	call	__os2_stub_VIOWRT
	ret
	.globl	hidden_impl
hidden_impl:
	ret

	.data
	.globl	counter
counter:
	.long	DllFunc
	.long	__os2_stub_VIOWRT

	.section	.drectve,"",@note
	.ascii	" -export:DllFunc -export:counter"
