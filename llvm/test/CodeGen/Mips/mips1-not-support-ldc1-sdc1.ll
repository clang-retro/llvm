; RUN: llc -mtriple=mipsel-linux-gnu -mcpu=mips1 < %s | FileCheck %s -check-prefix=MIPS1-LE
; RUN: llc -mtriple=mips-linux-gnu -mcpu=mips1 < %s | FileCheck %s -check-prefix=MIPS1-BE

@test = global double 1.000000e+00, align 8

define double @test_lwc1() {
; MIPS1-LE-LABEL: test_lwc1:
; MIPS1-LE:       # %bb.0: # %entry
; MIPS1-LE-NEXT:    lui	$1, %hi(test)
; MIPS1-LE-NEXT:    lwc1 $f1, %lo(test+4)($1)
; MIPS1-LE-NEXT:    lwc1 $f0, %lo(test)($1)
; MIPS1-LE-NEXT:    jr $ra
; MIPS1-LE-NEXT:    nop

; MIPS1-BE-LABEL: test_lwc1:
; MIPS1-BE:       # %bb.0: # %entry
; MIPS1-BE-NEXT:    lui	$1, %hi(test)
; MIPS1-BE-NEXT:    lwc1 $f1, %lo(test)($1)
; MIPS1-BE-NEXT:    lwc1 $f0, %lo(test+4)($1)
; MIPS1-BE-NEXT:    jr $ra
; MIPS1-BE-NEXT:    nop
entry:
  %0 = load double, ptr @test, align 8
  ret double %0
}

define void @test_swc1(double %a) #0 {
; MIPS1-LE-LABEL: test_swc1:
; MIPS1-LE:       # %bb.0: # %entry
; MIPS1-LE-NEXT:    lui	$1, %hi(test)
; MIPS1-LE-NEXT:    swc1 $f13, %lo(test+4)($1)
; MIPS1-LE-NEXT:    jr $ra
; MIPS1-LE-NEXT:    swc1 $f12, %lo(test)($1)

; MIPS1-BE-LABEL: test_swc1:
; MIPS1-BE:       # %bb.0: # %entry
; MIPS1-BE-NEXT:    lui	$1, %hi(test)
; MIPS1-BE-NEXT:    swc1 $f12, %lo(test+4)($1)
; MIPS1-BE-NEXT:    jr $ra
; MIPS1-BE-NEXT:    swc1 $f13, %lo(test)($1)
entry:
  store double %a, ptr @test, align 8
  ret void
}


; A double from the constant pool: both words need the %lo of the entry.
define double @test_lwc1_cp(double %a) {
; MIPS1-LE-LABEL: test_lwc1_cp:
; MIPS1-LE:       # %bb.0: # %entry
; MIPS1-LE-NEXT:    lui	$1, %hi($CPI2_0)
; MIPS1-LE-NEXT:    lwc1 $f1, %lo($CPI2_0+4)($1)
; MIPS1-LE-NEXT:    lwc1 $f0, %lo($CPI2_0)($1)
; MIPS1-LE-NEXT:    jr $ra
; MIPS1-LE-NEXT:    mul.d $f0, $f12, $f0

; MIPS1-BE-LABEL: test_lwc1_cp:
; MIPS1-BE:       # %bb.0: # %entry
; MIPS1-BE-NEXT:    lui	$1, %hi($CPI2_0)
; MIPS1-BE-NEXT:    lwc1 $f1, %lo($CPI2_0)($1)
; MIPS1-BE-NEXT:    lwc1 $f0, %lo($CPI2_0+4)($1)
; MIPS1-BE-NEXT:    jr $ra
; MIPS1-BE-NEXT:    mul.d $f0, $f12, $f0
entry:
  %r = fmul double %a, 3.000000e+00
  ret double %r
}
