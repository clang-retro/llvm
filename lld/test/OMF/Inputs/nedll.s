# Code and an export for ne-directives.s and ne-errors.s.
	.text
	.globl	FOO
FOO:
	lretw
	.globl	bar_impl
bar_impl:
	lretw
	.globl	HIDDEN
HIDDEN:
	lretw
internal:
	lretw

	.data
	.globl	table
table:
	.short	internal
	.short	internal@SEG

	.section	.omf.exports,"",@progbits
	.asciz	"FOO"
