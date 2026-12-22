# 16-bit OMF code for lx-dll.s: stubs that call 16-bit DLL functions, as
# in libos2.a of the OS/2 SDK. One segment holds both.
	.text
	.globl	__os2_stub_VIOWRT
__os2_stub_VIOWRT:
	lcallw	$VIO16WRT@SEG, $VIO16WRT
	lretw
	.globl	__os2_stub_UNUSED
__os2_stub_UNUSED:
	lcallw	$VIO16UNUSED@SEG, $VIO16UNUSED
	lretw
