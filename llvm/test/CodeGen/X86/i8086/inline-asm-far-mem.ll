; An inline asm operand with "r|m" alternatives and a far address (address
; space 2 of the large model) uses the register alternative: a memory operand
; has a 16-bit offset only, so the far address cannot be its address.
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=large -O0 < %s | FileCheck %s
; RUN: llc -mtriple=i8086-pc-msdos -target-abi=large < %s | FileCheck %s

define void @keep(ptr addrspace(2) %p) {
; CHECK-LABEL: keep:
; CHECK:         movw %es:{{.*}}, %[[R:[a-z]+]]
; CHECK:         #APP
; CHECK-NEXT:    #NO_APP
; CHECK:         movw %{{[a-z]+}}, %es:
  %v = load i32, ptr addrspace(2) %p
  call void asm sideeffect "", "=*r|m,0,~{memory}"(ptr addrspace(2) elementtype(i32) %p, i32 %v)
  ret void
}
