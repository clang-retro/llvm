; The bundle order pass changes the order of the instructions in a group, so
; that the object streamer makes fewer bundles. After the call, 'zxt4' (I unit)
; first makes a bundle with a nop in its M slot. 'mov r1 = r32' (A unit) can
; go first and fill that slot. 'zxt4 r3 = r8' reads r8 and 'sub' writes it, so
; they keep their order (a read before a write in a group reads the old value).
; RUN: llc -mtriple=ia64 -O2 < %s | FileCheck %s
; RUN: llc -mtriple=ia64 -O2 -ia64-bundle-order=false < %s \
; RUN:   | FileCheck %s --check-prefix=OFF
; RUN: llc -mtriple=ia64 -O2 -filetype=obj < %s | llvm-readelf -S - \
; RUN:   | FileCheck %s --check-prefix=OBJ
; RUN: llc -mtriple=ia64 -O2 -ia64-bundle-order=false -filetype=obj < %s \
; RUN:   | llvm-readelf -S - | FileCheck %s --check-prefix=OBJOFF

declare i64 @g(i64)

; CHECK-LABEL: f#:
; CHECK:       br.call.sptk rp = g#
; CHECK-NEXT:  ;;
; CHECK-NEXT:  mov r1 = r32
; CHECK-NEXT:  zxt4 r3 = r8
; CHECK-NEXT:  sub r8 = r33, r8
; CHECK-NEXT:  ;;

; OFF-LABEL:   f#:
; OFF:         br.call.sptk rp = g#
; OFF-NEXT:    ;;
; OFF-NEXT:    zxt4 r3 = r8
; OFF-NEXT:    sub r8 = r33, r8
; OFF-NEXT:    mov r1 = r32
; OFF-NEXT:    ;;

; Nine bundles, not ten.
; OBJ:    .text PROGBITS {{[0-9a-f]+}} {{[0-9a-f]+}} 000090
; OBJOFF: .text PROGBITS {{[0-9a-f]+}} {{[0-9a-f]+}} 0000a0
define i64 @f(i64 %a, i64 %b) {
  %c = call i64 @g(i64 %a)
  %t = trunc i64 %c to i32
  %z = zext i32 %t to i64
  %s = sub i64 %b, %c
  %r = mul i64 %z, %s
  ret i64 %r
}
