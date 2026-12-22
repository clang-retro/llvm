# Archives: a member is loaded when it defines a name that the program
# needs, whatever the order of the archives on the command line.

# RUN: rm -rf %t && mkdir %t
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %s -o %t/main.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %S/Inputs/archive1.s -o %t/a1.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %S/Inputs/archive2.s -o %t/a2.o
# RUN: llvm-mc -triple=i8086-pc-msdos -filetype=obj %S/Inputs/archive3.s -o %t/a3.o
# RUN: llvm-ar rcs %t/libfirst.a %t/a2.o %t/a3.o
# RUN: llvm-ar rcs %t/second.lib %t/a1.o

# libfirst.a comes before the member that needs second from it.
# RUN: omf-ld -o %t/out.exe %t/main.o -L%t -lfirst -lsecond --Map=%t/out.map
# RUN: FileCheck %s < %t/out.map
# RUN: omf-ld -o %t/out2.exe -L%t %t/libfirst.a %t/main.o -l:second.lib
# RUN: cmp %t/out.exe %t/out2.exe

# CHECK:     Module: {{.*}}main.o
# CHECK-NEXT: 0000:0000       _start
# CHECK:     Module: {{.*}}second.lib(a1.o)
# CHECK-NEXT: 0000:0008       used
# CHECK:     Module: {{.*}}libfirst.a(a2.o)
# CHECK-NEXT: 0000:000c       second
# CHECK-NOT: unused

# RUN: not omf-ld -o %t/out3.exe %t/main.o -L%t -lmissing 2>&1 \
# RUN:   | FileCheck %s --check-prefix=MISSING
# MISSING: error: unable to find library -lmissing

	.text
	.globl	_start
_start:
	call	used
	movw	$0x4c00, %ax
	int	$0x21
