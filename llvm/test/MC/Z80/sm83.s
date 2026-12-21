# RUN: llvm-mc -triple=sm83 -show-encoding %s | FileCheck %s
# RUN: not llvm-mc -triple=z80 %s 2>&1 | FileCheck --check-prefix=Z80 %s

# The instructions of the SM83 (the Game Boy CPU), and its other spellings
# of them.

	ld	a, (hl+)
# CHECK: ldi a, (hl) ; encoding: [0x2a]
# Z80: [[@LINE-2]]:2: error: instruction requires an SM83
	ldi	a, (hl)
# CHECK: ldi a, (hl) ; encoding: [0x2a]
	ld	a, (hld)
# CHECK: ldd a, (hl) ; encoding: [0x3a]
	ld	(hl+), a
# CHECK: ldi (hl), a ; encoding: [0x22]
	ld	(hl-), a
# CHECK: ldd (hl), a ; encoding: [0x32]
	ldh	a, (0x44)
# CHECK: ldh a, (68) ; encoding: [0xf0,0x44]
	ldh	(0x40), a
# CHECK: ldh (64), a ; encoding: [0xe0,0x40]
	ld	a, (c)
# CHECK: ldh a, (c) ; encoding: [0xf2]
	ldh	(c), a
# CHECK: ldh (c), a ; encoding: [0xe2]
	ld	a, (0xc000)
# CHECK: ld a, (49152) ; encoding: [0xfa,0x00,0xc0]
	ld	(0xc001), a
# CHECK: ld (49153), a ; encoding: [0xea,0x01,0xc0]
	ld	(0xc002), sp
# CHECK: ld (49154), sp ; encoding: [0x08,0x02,0xc0]
	add	sp, -4
# CHECK: add sp, -4 ; encoding: [0xe8,0xfc]
	ld	hl, sp+5
# CHECK: ld hl, sp+5 ; encoding: [0xf8,0x05]
	ld	hl, sp-3
# CHECK: ld hl, sp-3 ; encoding: [0xf8,0xfd]
	swap	b
# CHECK: swap b ; encoding: [0xcb,0x30]
	swap	(hl)
# CHECK: swap (hl) ; encoding: [0xcb,0x36]
	stop
# CHECK: stop ; encoding: [0x10,0x00]
	reti
# CHECK: reti ; encoding: [0xd9]

# The Z80 additions that the SM83 has: relative jumps and the CB group.
	jr	nz, 0
# CHECK: jr nz, 0 ; encoding: [0x20,0x00]
	bit	7, h
# CHECK: bit 7, h ; encoding: [0xcb,0x7c]
	srl	a
# CHECK: srl a ; encoding: [0xcb,0x3f]
