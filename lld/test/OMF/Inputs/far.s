# A far function for ne-exe.s: with -target-abi=large it is in a code
# segment of its own.
	.text
	.globl	farfn
farfn:
	lretw
