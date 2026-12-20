; RUN: llc -mtriple=m68k-amigaos -mcpu=M68000 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s --check-prefix=M68000
; RUN: llc -mtriple=m68k-amigaos -mcpu=M68020 -verify-machineinstrs < %s \
; RUN:   | FileCheck %s --check-prefix=M68020

; The store of the decremented value changes the condition codes between the
; ADD that sets them and the branch that tests them, so they are saved. On
; the 68000 there is no MOVE from CCR, and MOVE from SR is privileged on the
; 68010 and later, where 68000 code also runs. So the 68000 saves the
; condition with Scc and tests it again; the 68020 uses MOVE from CCR.

declare void @g()

; M68000-LABEL: dec:
; M68000:         add.l (-36,%a0), [[V:%d[0-7]]]
; M68000-NEXT:    sne [[C:%d[0-7]]]
; M68000-NEXT:    move.l [[V]], (-36,%a0)
; M68000-NEXT:    cmpi.b #0, [[C]]
; M68000-NEXT:    b{{eq|ne}}
; M68000-NOT:     %sr

; M68020-LABEL: dec:
; M68020:         move.w %ccr, [[S:%d[0-7]]]
; M68020:         move.w [[S]], %ccr
define void @dec(ptr %p) {
  %isnull = icmp eq ptr %p, null
  br i1 %isnull, label %done, label %body

body:
  %field = getelementptr inbounds i8, ptr %p, i32 -36
  %old = load i32, ptr %field, align 2
  %new = add i32 %old, -1
  store i32 %new, ptr %field, align 2
  %zero = icmp eq i32 %new, 0
  br i1 %zero, label %call, label %done

call:
  tail call void @g()
  br label %done

done:
  ret void
}
