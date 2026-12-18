! SH-DSP test program for run.sh. The same source is assembled by llvm-mc
! and by GNU as. The two object files must have the same bytes.
!
! int dsp_mac(const short *x, const short *y, int *out)
!   out[0] = (x[0] + y[0]) << 16 (padd)
!   out[1] = x[0] * y[0] * 2     (pmuls: a fixed-point product)
!   out[2] = out[0] >> 16        (psha)
!   out[3] = the sum of x[i] * y[i] * 2 for i = 0 to 7 (a repeat loop)
!   Returns the number of loop iterations (7).
!
! The "repeat" macro of GNU as is not used, because it needs the loop
! relocations. The loop is set with ldrs, ldre and setrc. The ldre label
! follows the rule of the GNU simulator (sh-elf-run): the last instruction
! of the loop is two instructions after the ldre label.
	.text
	.align	2
	.global	_dsp_mac
_dsp_mac:
	mov	r6,r2
	mov	r4,r1
	mov	r5,r3
	mov	r5,r6
	movx.w	@r4+,x0	movy.w	@r6+,y0
	nopx	nopy
	padd	x0,y0,a0
	movs.l	a0,@r2+
	pmuls	x0,y0,m0
	nopx	nopy
	pcopy	m0,a1
	movs.l	a1,@r2+
	psha	#-16,a0
	movs.l	a0,@r2+
	pclr	a0
	mov	#0,r0
	mov	r1,r4
	mov	r3,r6
	movx.w	@r4+,x0	movy.w	@r6+,y0
	pmuls	x0,y0,m0
	movx.w	@r4+,x0	movy.w	@r6+,y0
	ldrs	1f
	ldre	2f
	setrc	#7
	nop
	nop
1:	padd	a0,m0,a0	pmuls	x0,y0,m0
2:	movx.w	@r4+,x0	movy.w	@r6+,y0
	add	#1,r0
	nop
	padd	a0,m0,a0
	movs.l	a0,@r2+
	rts
	nop
