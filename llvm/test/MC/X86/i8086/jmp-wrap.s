# In 16-bit code a near jump reaches any byte of the 64 KB segment: IP
# wraps, so a forward jump of more than 32 KB has a negative displacement.
# RUN: llvm-mc -triple=i8086-unknown-unknown -filetype=obj %s -o %t
# RUN: llvm-objdump -d %t | FileCheck %s

# CHECK: 0: e9 fb 9f
	.code16
	jmp	far_label
	.fill	0x9ffb, 1, 0x90
far_label:
	ret
