## Test the diagnostics of the Alpha assembler.

# RUN: not llvm-mc -triple=alpha-pc-windows-gnu %s 2>&1 | FileCheck %s

# CHECK: :[[@LINE+1]]:9: error: displacement must be in the range [-32768, 32767] or use %hi() or %lo()
lda t0, 32768(sp)
# CHECK: :[[@LINE+1]]:10: error: literal must be in the range [0, 255]
addq t0, 256, t1
# CHECK: :[[@LINE+1]]:10: error: function must be in the range [0, 67108863]
call_pal 0x4000000
# CHECK: :[[@LINE+1]]:1: error: invalid instruction mnemonic
foo t0, t1
# CHECK: :[[@LINE+1]]:10: error: unknown operator; expected %hi or %lo
lda t0, %gp(sym)(t0)
# CHECK: :[[@LINE+1]]:9: error: displacement must be in the range [-32768, 32767] or use %hi() or %lo()
lda t0, sym(t0)
# CHECK: :[[@LINE+1]]:11: error: expected a register
lda t0, 0(sym)
# CHECK: :[[@LINE+1]]:10: error: literal must be in the range [0, 255]
addq t0, f1, t2
