# RUN: not llvm-mc -triple=sm83 %s 2>&1 | FileCheck %s

# The 8080 and Z80 instructions that the SM83 does not have.

	ex	de, hl
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	ex	(sp), hl
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	ld	hl, (0x1234)
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	ld	(0x1234), hl
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	in	a, (0x10)
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	out	(0x10), a
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	jp	pe, 0
# CHECK: [[@LINE-1]]:2: error: the SM83 has no parity or sign condition
	call	m, 0
# CHECK: [[@LINE-1]]:2: error: the SM83 has no parity or sign condition
	ret	p
# CHECK: [[@LINE-1]]:2: error: the SM83 has no parity or sign condition
	exx
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	djnz	0
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	ld	a, (ix+1)
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
	sbc	hl, de
# CHECK: [[@LINE-1]]:2: error: instruction is not available on the SM83
