# DEC Alpha in clang

Clang compiles C and C++ for Windows NT on DEC Alpha. The target is
`alpha-pc-windows-gnu` (MinGW, Itanium C++ ABI) or
`alpha-pc-windows-msvc` (Microsoft C++ ABI).

## Use

```sh
clang --target=alpha-pc-windows-gnu -mcpu=ev56 -O2 -c prog.c -o prog.obj
```

With the `-gnu` triple, the driver uses the MinGW toolchain and links
with `ld.lld -m alphape`. A sysroot with the C runtime and the import
libraries comes in step A5.

## Types

| Type | Size in bytes | Alignment in bytes |
| --- | --- | --- |
| `int`, `long` | 4 | 4 |
| `long long` | 8 | 8 |
| pointer, `size_t` | 4 | 4 |
| `float` | 4 | 4 |
| `double`, `long double` | 8 | 8 |
| `wchar_t` | 2 | 2 |

The registers have 64 bits. A pointer or a 32-bit integer in a register
is sign-extended to 64 bits, also when the type is unsigned. There is no
`__int128`. The largest alignment (`__BIGGEST_ALIGNMENT__`) is 16.

## CPUs

`-mcpu=` selects the CPU: `generic` (the default), `ev4`, `ev45`, `ev5`,
`ev56`, `pca56`, `ev6` or `ev67`. The CPU gives the instruction set
extensions.

## Predefined macros

| Macro | When |
| --- | --- |
| `__alpha`, `__alpha__` | Always |
| `_WIN32` | Always. Windows NT on the Alpha is 32-bit Windows, so clang does not define `_WIN64`, `WIN64` or `__MINGW64__`. |
| `_ALPHA_` | `-gnu` environment |
| `_M_ALPHA` (value 1) | `-msvc` environment |
| `__alpha_ev4__`, `__alpha_ev5__`, `__alpha_ev6__` | The family of the CPU |
| `__alpha_bwx__`, `__alpha_fix__`, `__alpha_cix__`, `__alpha_max__` | The CPU has the extension |

Clang ignores the x86 calling convention keywords (`__stdcall`,
`__fastcall` and others) of the Windows headers.

## Calling convention

The code is in `clang/lib/CodeGen/Targets/Alpha.cpp`. The back end assigns
the registers.

- Each argument uses one or more 8-byte slots. The first six slots go in
  `a0` to `a5`, or in `f16` to `f21` for a floating-point value. The other
  slots go on the stack.
- A `char` or `short` argument is extended by its sign. An `int`,
  `unsigned int` or `long` argument is sign-extended.
- A structure or union goes in slots as if it were in memory. Clang
  passes it as an array of `i64`. Floating-point members go in integer
  registers.
- A `_Complex` value uses two slots. Each part goes in a floating-point
  register.
- A structure or union result goes in memory. The caller gives the address
  as a hidden first argument. A scalar result goes in `v0` or `f0`. A
  `_Complex` result goes in `f0` and `f1`.
- A C++ class that cannot be copied as bytes goes in memory, and its
  address goes in a slot.

## Variable arguments

`va_list` is a structure. It is not an array:

```c
typedef struct {
  char *__base;  /* The saved a0 slot. The stack arguments follow it. */
  int __offset;  /* The byte offset of the next argument. */
} va_list;
```

The function saves `a0` to `a5` in the 48 bytes below the stack arguments,
and `f16` to `f21` in the 48 bytes below these. `va_arg` reads a value at
`__base + __offset`. A `float`, `double` or `_Complex` part in one of the
first six slots comes from `__base + __offset - 48`. A `float` from a
register is in the register format (a `double`), so `va_arg` converts it.
Then `va_arg` adds the size of the slots of the value to `__offset`.

## Atomic operations

Atomic operations of 1, 2, 4 and 8 bytes are lock-free. The back end
makes `LDx_L` and `STx_C` loops (see
[DEC Alpha code generator](alpha-codegen.md)). Thus the `Interlocked`
intrinsics of the Windows headers need no library.

## Tests

`clang/test/CodeGen/alpha-abi.c`, `clang/test/Preprocessor/alpha-target.c`
and `clang/test/Driver/alpha-windows.c`. The `clang-retro Alpha tests`
workflow runs them.
