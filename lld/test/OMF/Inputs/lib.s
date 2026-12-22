# Functions for exe.s: a near one and a far one.
	.text
	.globl	print
print:
	movb	$9, %ah
	int	$0x21
	ret
	.globl	farfn
farfn:
	lretw
