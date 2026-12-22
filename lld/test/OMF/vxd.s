# A Windows VxD from an i386 COFF object. Each section goes into a locked,
# init or pageable object for code or data, by its name. The loader puts
# each object at an address of its own: each absolute address is a 32-bit
# offset fixup, and each call to a different object a self-relative one.
# The header has the device ID and the DDK version of the DDB.

# RUN: llvm-mc -triple=i386-pc-windows-gnu -filetype=obj %s -o %t.o
# RUN: rm -rf %t.dir && mkdir %t.dir && cd %t.dir
# RUN: omf-ld --format=vxd --vxd-type=dynamic --module-name=TEST \
# RUN:   --export=TEST_DDB.1=_TEST_DDB -o TEST.VXD %t.o --Map=test.map
# RUN: %python %S/Inputs/lxdump.py TEST.VXD --fixups | FileCheck %s
# RUN: FileCheck %s --check-prefix=MAP < test.map
# RUN: od -A x -t x2 -j 0x140 -N 4 TEST.VXD | FileCheck %s --check-prefix=VER

# CHECK:      LE stub=128 cpu=2 os=4 flags=00038000
# CHECK:      object 1: size=0x11 base=0x0 pages=1 read exec preload big
# CHECK-NEXT:   page 1:
# CHECK-NEXT:     rel32 at 001 -> obj 2:0
# CHECK-NEXT:     offset32 at 006 -> obj 4:50
# CHECK-NEXT:     rel32 at 00b -> obj 3:0
# CHECK-NEXT: object 2: size=0xb base=0x1000 pages=1 read exec discardable big
# CHECK-NEXT:   page 2:
# CHECK-NEXT:     rel32 at 001 -> obj 1:10
# CHECK-NEXT:     offset32 at 006 -> obj 5:0
# CHECK-NEXT: object 3: size=0x6 base=0x2000 pages=1 read exec big
# CHECK-NEXT:   page 3:
# CHECK-NEXT:     offset32 at 001 -> obj 6:0
# CHECK-NEXT: object 4: size=0x54 base=0x3000 pages=1 read write shared preload big
# CHECK-NEXT:   page 4:
# CHECK-NEXT:     offset32 at 018 -> obj 1:0
# CHECK-NEXT:     offset32 at 050 -> obj 1:10
# CHECK-NEXT: object 5: size=0x4 base=0x4000 pages=1 read write discardable shared big
# CHECK-NEXT:   page 5:
# CHECK-NEXT: object 6: size=0x4 base=0x5000 pages=1 read write shared big
# CHECK-NEXT:   page 6:
# CHECK-NEXT:     offset32 at 000 -> obj 4:0
# CHECK-NEXT: entry 1: 4:0 flags=01
# CHECK-NEXT: resident 0: TEST
# CHECK-NEXT: nonresident 1: TEST_DDB

# MAP:      _LTEXT                 CODE           AUTO           0001:00000000   00000011
# MAP:      _PDATA                 DATA           AUTO           0006:00000000   00000004
# MAP:      Module: {{.*}}.o
# MAP-NEXT: 0001:00000000  _TEST_Control
# MAP-NEXT: 0001:00000010  _helper
# MAP-NEXT: 0002:00000000  _init_fn

# The device ID (1234h) and the DDK version (4.00), at 0C0h in the header.
# VER: 000140 1234 0400

# The kinds of VxD and the directive.
# RUN: omf-ld --format=vxd --export=TEST_DDB.1=_TEST_DDB -o w31.vxd %t.o
# RUN: %python %S/Inputs/lxdump.py w31.vxd | FileCheck %s --check-prefix=W31
# W31: LE stub=128 cpu=2 os=4 flags=00008020
# RUN: echo 'format windows vxd static' > static.lnk
# RUN: echo 'export TEST_DDB.1=_TEST_DDB' >> static.lnk
# RUN: omf-ld -o static.vxd %t.o @static.lnk
# RUN: %python %S/Inputs/lxdump.py static.vxd | FileCheck %s --check-prefix=STATIC
# STATIC: LE stub=128 cpu=2 os=4 flags=00028000

# RUN: not omf-ld --format=vxd -o x.vxd %t.o 2>&1 | FileCheck %s --check-prefix=NOEXP
# NOEXP: error: a VxD exports one symbol, its DDB: give one --export
# RUN: not omf-ld --format=vxd --dll --export=TEST_DDB.1=_TEST_DDB -o x.vxd %t.o 2>&1 \
# RUN:   | FileCheck %s --check-prefix=DLL
# DLL: error: --dll is not an option for --format=vxd
# RUN: not omf-ld --format=le --vxd-type=static -o x.exe %t.o 2>&1 \
# RUN:   | FileCheck %s --check-prefix=TYPE
# TYPE: error: --vxd-type needs --format=vxd

	.text
	.globl	_TEST_Control
_TEST_Control:
	call	_init_fn
	movl	$_counter, %eax
	call	_paged_fn
	ret

	.section	_ITEXT,"xr"
_init_fn:
	call	_helper
	movl	_init_data, %eax
	ret

	.section	_PTEXT,"xr"
	.globl	_paged_fn
_paged_fn:
	movl	_paged_data, %eax
	ret

	.text
_helper:
	ret

	.data
	.globl	_TEST_DDB
_TEST_DDB:
	.long	0
	.short	0x400, 0x1234
	.byte	1, 0
	.short	0
	.ascii	"TEST    "
	.long	0x80000000
	.long	_TEST_Control
	.fill	0x3c - 0x1c, 1, 0
	.long	0x50726576, 0x50, 0x52737631, 0x52737632, 0x52737633
_counter:
	.long	_helper

	.section	_IDATA,"dw"
_init_data:
	.long	1

	.section	_PDATA,"dw"
_paged_data:
	.long	_TEST_DDB
