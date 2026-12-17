; Windows CE on MIPS: COFF objects for IMAGE_FILE_MACHINE_R4000, as on
; Windows NT, but without the NT .pdata function table, because CE uses
; SjLj exceptions.

; RUN: llc -mtriple=mipsel-pc-wince5.0-gnu -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -h -S %t.o | FileCheck %s
; RUN: llc -mtriple=mipsel-pc-windows-gnu -filetype=obj < %s -o %t.nt.o
; RUN: llvm-readobj -S %t.nt.o | FileCheck %s --check-prefix=NT

; CHECK: Machine: IMAGE_FILE_MACHINE_R4000 (0x166)
; CHECK-NOT: Name: .pdata
; NT: Name: .pdata

define i32 @f(i32 %x) {
  %r = call i32 @g(i32 %x)
  ret i32 %r
}

declare i32 @g(i32)
