; The constant pool entry for a call target and for a global address gets an
; R_SH_DIR32 relocation, in both byte orders.
; RUN: llc -mtriple=sh4el-unknown-elf -mcpu=sh4 -filetype=obj < %s -o %t.o
; RUN: llvm-readobj -h -r %t.o | FileCheck %s
; RUN: llc -mtriple=sh4eb-unknown-elf -mcpu=sh4 -filetype=obj < %s -o %t.be.o
; RUN: llvm-readobj -h -r %t.be.o | FileCheck %s --check-prefix=BE

; CHECK: Format: elf32-sh-linux
; CHECK: Machine: EM_SH (0x2A)
; CHECK: Relocations [
; CHECK-DAG: R_SH_DIR32 _ext 0x0
; CHECK-DAG: R_SH_DIR32 _g 0x0
; BE: Format: elf32-shbig-linux
; BE: Machine: EM_SH (0x2A)
; BE: R_SH_DIR32

@g = external global i32
declare void @ext()

define i32 @f() {
  call void @ext()
  %v = load i32, ptr @g
  ret i32 %v
}
