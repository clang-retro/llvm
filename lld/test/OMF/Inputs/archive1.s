# Archive members for archive.s: used defines what the program needs, and
# needs more from second; unused is not loaded.
	.text
	.globl	used
used:
	call	second
	ret
