# Windows CE on SuperH

This page tells how clang, LLVM and lld make Windows CE programs for the
SH-3 and the SH-4. For the SuperH back end, see [SuperH](superh.md).

## Triples

| Triple | CPU | COFF machine type |
| --- | --- | --- |
| `sh3-pc-wince5.0-gnu` | SH-3, no FPU | `IMAGE_FILE_MACHINE_SH3` (0x1A2) |
| `sh4-pc-wince5.0-gnu` | SH-4, FPU | `IMAGE_FILE_MACHINE_SH4` (0x1A6) |

Windows CE on SuperH is little endian. The version in the triple sets
`_WIN32_WCE` and `UNDER_CE`, as on the other Windows CE targets. If the
triple has no ISA number (`sh-pc-wince`), the CPU is the SH-3.

## Macros

clang defines the GCC SuperH macros, the MinGW and Windows CE macros, and
these macros:

- `SHx`, `_SHX_` and `_M_SH`;
- `SH3` and `_SH3_` on the SH-3, `SH4` and `_SH4_` on the SH-4.

## ABI

The ABI is the Microsoft SuperH ABI. It is not the GCC SuperH ABI.

- `long long` and `double` have 8-byte alignment in structures.
  `wchar_t` is `unsigned short`.
- The arguments fill 4-byte slots in sequence. Slots are not aligned to
  8 bytes.
- Slots 0 to 3 go in `r4` to `r7`. A `float` in slot N goes in
  `fr(4+N)`. A `double` in slots 0 and 1 goes in `dr4`. A `double` in
  slots 2 and 3 goes in `dr6`. A `double` in slots 1 and 2 goes in
  memory.
- The caller always keeps a 16-byte home area for slots 0 to 3. The
  stack arguments start at offset 16 from `r15`.
- A structure or a union goes in words, in the slots.
- A variable floating-point argument goes in integer words. The callee
  writes the unnamed `r4` to `r7` into the home area. Thus `va_list` is
  a pointer (`char *`) to the next slot.
- An integer or a pointer of 32 bits or less returns in `r0`. A `float`
  returns in `fr0`, and a `double` on the SH-4 returns in `dr0`. All other
  values, all structures and `long long` return in memory. The caller
  gives the address of the memory in the first slot (`r4`).
- On the SH-4, `FPSCR.PR` is 0 (single precision) at calls. clang adds
  the feature `+fpu-single`.
- Exceptions use SjLj. There is no `.pdata` function table.
- Thread-local variables use emulated TLS (`__emutls_get_address`).
- Windows CE runs on one processor. Atomic loads and stores of 32 bits and
  less are usual `mov` instructions, and a fence makes no code. The
  read-modify-write operations call the `__sync_*` routines. The CE
  runtime makes these routines with `InterlockedCompareExchange`.

## Objects and linking

- The back end writes COFF objects. The compiler loads each address from a
  literal word, so the objects use `IMAGE_REL_SH3_DIRECT32` (and
  `IMAGE_REL_SH3_DIRECT32_NB`, `IMAGE_REL_SH3_SECREL` and
  `IMAGE_REL_SH3_SECTION` for debug data). A PC-relative instruction must
  refer to a label in the same section.
- clang links with lld. The MinGW emulation is `shpe` for the SH-3 and
  `sh4pe` for the SH-4. The subsystem is `windowsce` and the image base is
  0x10000.
- lld writes this import thunk:

  ```
  mov.l  @(4,pc),r0   ! r0 = address of the IAT entry
  mov.l  @r0,r0       ! r0 = address of the function
  jmp    @r0
  nop
  .long  __imp_<name>
  ```

  The literal word has an `IMAGE_REL_BASED_HIGHLOW` base relocation.
- `llvm-dlltool -m sh3` and `llvm-dlltool -m sh4` make the import
  libraries. `llvm-lib` accepts `/machine:sh3`, `/machine:sh3dsp` and
  `/machine:sh4`.

## Tests

- `llvm/test/CodeGen/SuperH/wince-cc.ll`: the calling convention.
- `llvm/test/MC/SuperH/wince-coff.s`: the COFF objects.
- `lld/test/COFF/superh-wince.s`: the link and the import thunk.
- `clang/test/CodeGen/superh-wince-abi.c`,
  `clang/test/Driver/superh-wince.c` and
  `clang/test/Preprocessor/superh-wince.c`: clang.
