# For comdat.s: a second copy of the "pick any" COMDAT inl, and a strong
# definition of weakfn, which replaces the weak (pick any) one.
	.section .text.inl,"axG",@progbits,inl,comdat
	.globl	inl
inl:
	movb	$2, %al
	ret

	.text
	.globl	weakfn
weakfn:
	movb	$4, %al
	ret
