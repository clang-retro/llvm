# IA-64 exceptions

This file tells how C++ exceptions work on IA-64 Linux.

## Model

The IA-64 target uses its own exception model (`ExceptionHandling::IA64`).
The model does not use DWARF call frame information. Each function has
an entry in `.IA_64.unwind` and its unwind descriptors in
`.IA_64.unwind_info`, as the IA-64 software conventions tell.

## Unwind information

For a function that has landing pads, or that can let an exception go
through it, the compiler writes these directives:

1. `.personality` with the personality routine (`__gxx_personality_v0`).
2. `.handlerdata`.
3. The language-specific data area (LSDA). The LSDA uses the same format
   as on other Itanium C++ ABI targets, with absolute pointers.
4. `.endp`.

The compiler writes `.vframe` when the function uses a frame pointer, and
`.spillsp` or `.spillpsp` for each callee-saved register (`r4`-`r7`) that
the prologue stores to the stack.

The unwind state of a block after an epilogue is not the state at the end
of the epilogue. When a block that returns is not the last block, the
compiler writes `.label_state 1` after the first `.body` and `.body` with
`.copy_state 1` at the start of the next block.

The call-site table has an entry for each call that can throw, also when
the call is not in a `try` range. Without these entries the personality
routine stops the program (`std::terminate`) when an exception goes
through the call.

## Landing pads

The exception object pointer is in `r15` and the type selector is in
`r16`. `__builtin_eh_return_data_regno` gives 15 to 18.

## Run time

libunwind reads `.IA_64.unwind` and the unwind descriptors. It finds the
caller frame from `ar.bsp`, `ar.pfs` and `b0`. Before it reads the
register stack it does `flushrs`. When it goes to a landing pad, it sets
`ar.bspstore`, `ar.rnat` and `ar.pfs` for the frame of the landing pad.

## C++ arguments

A class that is not trivial for calls goes to a function as a pointer to
a copy, as the Itanium C++ ABI tells. Before this change such a class went
in registers, and the copy constructor and destructor did not agree with
the caller.

## Software pipelining

A `while` loop (with `br.wtop`) that the pipeliner schedules can only be
expanded by the IA-64 code. The generic expander and the window scheduler
do not change these loops. Refer to [IA-64 while loops](ia64-while-loops.md).

## Tests

- `llvm/test/CodeGen/IA64/eh-personality.ll`
- `llvm/test/CodeGen/IA64/unwind-copy-state.ll`
- `llvm/test/CodeGen/IA64/swp-while-window.ll`
- `llvm/test/MC/IA64/unwind-personality.s`
- `clang/test/CodeGenCXX/ia64-nontrivial-args.cpp`
- `clang/test/Driver/ia64-linux-cxx.cpp`
- The C++26 test in unix-sdk runs in the Ski emulator.
