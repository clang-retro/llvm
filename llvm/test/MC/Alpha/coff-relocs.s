## Test the COFF relocations of Alpha instructions and data. REFHI is
## followed by PAIR, which holds the low 16 bits of the addend.

# RUN: llvm-mc -triple=alpha-pc-windows-gnu -filetype=obj %s -o %t.obj
# RUN: llvm-readobj -h -r %t.obj | FileCheck %s
# RUN: llvm-objdump -d %t.obj | FileCheck %s --check-prefix=DIS

# CHECK:      Machine: IMAGE_FILE_MACHINE_ALPHA (0x184)
# CHECK:      Section (1) .text {
# CHECK-NEXT:   0x0 IMAGE_REL_ALPHA_REFHI data
# CHECK-NEXT:   0x0 IMAGE_REL_ALPHA_PAIR 0
# CHECK-NEXT:   0x4 IMAGE_REL_ALPHA_REFLO data
# CHECK-NEXT:   0x8 IMAGE_REL_ALPHA_REFHI data
# CHECK-NEXT:   0x8 IMAGE_REL_ALPHA_PAIR -32768
# CHECK-NEXT:   0xC IMAGE_REL_ALPHA_REFLO data
# CHECK-NEXT:   0x10 IMAGE_REL_ALPHA_REFHI ext
# CHECK-NEXT:   0x10 IMAGE_REL_ALPHA_PAIR -4
# CHECK-NEXT:   0x14 IMAGE_REL_ALPHA_REFLO ext
# CHECK-NEXT:   0x18 IMAGE_REL_ALPHA_BRADDR ext
# CHECK-NEXT:   0x1C IMAGE_REL_ALPHA_HINT ext
# CHECK-NEXT: }
# CHECK-NEXT: Section (2) .data {
# CHECK-NEXT:   0x0 IMAGE_REL_ALPHA_REFLONG func
# CHECK-NEXT:   0x4 IMAGE_REL_ALPHA_REFQUAD ext
# CHECK-NEXT:   0xC IMAGE_REL_ALPHA_REFLONGNB func
# CHECK-NEXT:   0x10 IMAGE_REL_ALPHA_SECREL data
# CHECK-NEXT:   0x14 IMAGE_REL_ALPHA_SECTION data
# CHECK-NEXT: }

## The instruction holds the high half, adjusted for the sign of the low
## half, and the low half of the addend.
# DIS:      0: 00 00 3f 24 ldah t0, 0(zero)
# DIS-NEXT: 4: 00 00 21 20 lda t0, 0(t0)
# DIS-NEXT: 8: 01 00 3f 24 ldah t0, 1(zero)
# DIS-NEXT: c: 00 80 21 20 lda t0, -32768(t0)
# DIS-NEXT: 10: 00 00 3f 24 ldah t0, 0(zero)
# DIS-NEXT: 14: fc ff 21 a0 ldl t0, -4(t0)
# DIS-NEXT: 18: 00 00 40 d3 bsr ra, 0x1c
# DIS-NEXT: 1c: 00 40 5b 6b jsr ra, (t12), 0
## Branches inside the section are resolved, so they have no relocation.
# DIS-NEXT: 20: 01 00 e0 c3 br 0x28
# DIS-NEXT: 24: fe ff 3f e4 beq t0, 0x20
# DIS-NEXT: 28: 00 40 5b 6b jsr ra, (t12), 0{{$}}
# DIS-NEXT: 2c: 01 80 fa 6b ret

	.text
	.globl	func
func:
	ldah	t0, %hi(data)(zero)
	lda	t0, %lo(data)(t0)
	ldah	t0, %hi(data+0x8000)(zero)
	lda	t0, %lo(data+0x8000)(t0)
	ldah	t0, %hi(ext-4)(zero)
	ldl	t0, %lo(ext-4)(t0)
	bsr	ra, ext
	jsr	ra, (t12), ext
.Lloop:
	br	.Lend
	beq	t0, .Lloop
.Lend:
	jsr	ra, (t12), .Lend2
.Lend2:
	ret

	.data
data:
	.long	func
	.quad	ext
	.rva	func
	.secrel32 data
	.secidx	data
