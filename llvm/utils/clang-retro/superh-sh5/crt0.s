! The start-up code of the SH-5 ABI test (SHcompact, GNU SH-5 simulator).
! The simulator takes the system call number in r2 and the arguments in
! r3 to r5, for trapa #34 in an SH-5 program.

	.text
	.global	start
	.global	_start
! Set the stack pointer, call main and exit with its result.
start:
_start:
	mov.l	.Lstack,r15
	mov.l	.Lmain,r0
	jsr	@r0
	nop
	mov	r2,r3
	mov	#1,r2		! SYS_exit
	trapa	#34
1:	bra	1b
	nop
	.align 2
.Lstack: .long	0x01000000
.Lmain:	.long	_main

! int sys_write(int fd, const char *buf, int len). The arguments are in
! r2 to r4 (the SH-5 ABI). The result is in r2.
	.global	_sys_write
_sys_write:
	mov	r4,r5
	mov	r3,r4
	mov	r2,r3
	mov	#4,r2		! SYS_write
	trapa	#34
	rts
	nop
