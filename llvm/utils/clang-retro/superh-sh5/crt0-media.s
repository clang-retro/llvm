! The start-up code of the SH-5 ABI test (SHmedia, GNU SH-5 simulator).
! In SHmedia mode, the simulator takes "trapa r0" with r0 = 34, the system
! call number in r2 and the arguments in r3 to r5.

	.text
	.global	start
	.global	_start
! Set the stack pointer, call main and exit with its result.
start:
_start:
	movi	0x100, r15
	shlli	r15, 16, r15	! 0x01000000
	pt	_main, tr0
	blink	tr0, r18
	add	r2, r63, r3
	movi	1, r2		! SYS_exit
	movi	34, r0
	trapa	r0

! int sys_write(int fd, const char *buf, int len). The arguments are in
! r2 to r4 (the SH-5 ABI). The result is in r2.
	.global	_sys_write
_sys_write:
	add	r4, r63, r5
	add	r3, r63, r4
	add	r2, r63, r3
	movi	4, r2		! SYS_write
	movi	34, r0
	trapa	r0
	ptabs	r18, tr0
	blink	tr0, r63
