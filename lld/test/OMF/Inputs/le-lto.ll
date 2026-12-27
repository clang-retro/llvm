; The bitcode for le-lto.test.

target datalayout = "e-m:e-p:32:32-p270:32:32-p271:32:32-p272:64:64-i128:128-f64:32:64-f80:32-n8:16:32-S128"
target triple = "i386-pc-msdos"

define i32 @value() {
  ret i32 42
}

define i32 @unused() {
  ret i32 7
}
