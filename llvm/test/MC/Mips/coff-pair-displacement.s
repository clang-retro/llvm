## Check that the IMAGE_REL_MIPS_PAIR entry after a REFHI entry holds the
## signed low 16 bits of the addend. The LUI instruction holds the high 16
## bits, with the carry adjustment for the sign of the low half.

# RUN: llvm-mc -filetype=obj -triple=mipsel-windows %s -o %t.obj
# RUN: llvm-readobj -r %t.obj | FileCheck %s
# RUN: llvm-objdump -d -r %t.obj | FileCheck %s --check-prefix=OBJDUMP

# CHECK:      0x0 IMAGE_REL_MIPS_REFHI sym
# CHECK-NEXT: 0x0 IMAGE_REL_MIPS_PAIR -28672
# CHECK-NEXT: 0x4 IMAGE_REL_MIPS_REFLO sym
# CHECK-NEXT: 0x8 IMAGE_REL_MIPS_REFHI sym
# CHECK-NEXT: 0x8 IMAGE_REL_MIPS_PAIR 4660

# OBJDUMP:      0: 01 00 01 3c lui $1, 0x1
# OBJDUMP-NEXT:    00000000: IMAGE_REL_MIPS_REFHI sym
# OBJDUMP-NEXT:    00000000: IMAGE_REL_MIPS_PAIR -28672
# OBJDUMP-NEXT: 4: 00 90 21 24 addiu $1, $1, -0x7000
# OBJDUMP:      8: 00 00 01 3c lui $1, 0x0
# OBJDUMP-NEXT:    00000008: IMAGE_REL_MIPS_REFHI sym
# OBJDUMP-NEXT:    00000008: IMAGE_REL_MIPS_PAIR 4660

  .set noat
  lui $1, %hi(sym+0x9000)
  addiu $1, $1, %lo(sym+0x9000)
  lui $1, %hi(sym+0x1234)
