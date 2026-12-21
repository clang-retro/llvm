# libc++ tests: results and known limits

This page gives the results of the full runs of the libc++ tests in
emulators, the fixes that came from them, and the failures that stay. For
the job itself, see [libc++ tests in emulators](libcxx-tests.md).

## First full run

Run: [clang-retro/llvm run 50736167301](https://github.com/clang-retro/llvm/actions/runs/50736167301),
on the toolchain of llvm `main` at `943ae47c2a`, with `-std=c++26`. Each
target has approximately 10,200 tests.

| Target | Pass | Fail | Unsupported | Xfail | Xpass | Pass rate |
|---|---|---|---|---|---|---|
| `i8086-large` | 8037 | 704 | 1447 | 13 | 6 | 91.9 % |
| `m68k-cdi` | 8307 | 363 | 1452 | 80 | 5 | 95.8 % |
| `i386-msdos` | 8791 | 222 | 1085 | 39 | 70 | 96.8 % |
| `ppc-macos9` | 8521 | 220 | 1445 | 19 | 2 | 97.5 % |

The first full run compiled all targets at `-O0`. The job now compiles the
`i8086-large` tests with `-Os`.

## Second full run

Run: [clang-retro/llvm run 50861372880](https://github.com/clang-retro/llvm/actions/runs/50861372880),
on the toolchain of llvm `main` at `12b7d427a6`. This toolchain has the
fixes in the sections below.

| Target | Pass | Fail | Unsupported | Xfail | Xpass | Pass rate | Change in pass |
|---|---|---|---|---|---|---|---|
| `i8086-large` | 8212 | 531 | 1350 | 108 | 6 | 93.9 % | +175 |
| `m68k-cdi` | 8367 | 370 | 1451 | 13 | 6 | 95.8 % | +60 |
| `i386-msdos` | 8871 | 221 | 986 | 129 | 0 | 97.6 % | +80 |
| `ppc-macos9` | 8522 | 219 | 1445 | 19 | 2 | 97.5 % | +1 |

The pass rate is pass divided by pass plus fail.

- `i8086-large`: 190 tests that failed now pass, and 17 tests that passed
  now fail. Of the 17, 11 have a function that becomes larger than
  64 KiB at `-Os` because of inlining, and 2 are the `-Os` bugs in
  [Bugs to examine](#bugs-to-examine).
- `m68k-cdi`: the atomics tests now link and run. Approximately 45 of
  them fail on the `static_assert` for the alignment of `int` (see
  [Limits of the targets](#limits-of-the-targets)). Before, they were
  expected failures.
- `i386-msdos`: the 70 unexpected passes are now expected results.
  `charconv.msvc/test.pass.cpp` failed one time. It uses a random seed,
  so the result can change from run to run.

## Fixes from the first sample runs

- `i8086-large`: a weak definition is a "pick any" COMDAT in OMF, and
  JWlink drops it when a strong definition is there. Tests that replace
  `operator new` now link.
- `i8086-large`: the OMF writer keeps room for the largest padding, so a
  code segment does not go over 64 KiB after JWlink drops duplicate
  COMDATs.
- `m68k-cdi`: libunwind reads the unwind tables in the module without
  changing them, so they are not in the 64 KiB data area.
- `ppc-macos9`: `<text_encoding>` saves and removes the `Macintosh` macro
  and puts it back at its end. A program that uses
  `text_encoding::id::Macintosh` by name must `#undef Macintosh` first.

## Fixes from the first full run

| Problem | Target | Tests | Fix |
|---|---|---|---|
| No `__sync_*` or generic `__atomic_*` functions | `m68k-cdi` | 26 | picolibc builds `unix-atomic.c` for OS-9, with the `__sync_*` calls |
| No `__atomic_is_lock_free` | `i386-msdos` | 70 unexpected passes | picolibc `unix-atomic.c` |
| `lgamma_r` called without the `_` prefix of C names | `i8086-large` | 15 | libc++ `<__math/gamma.h>` uses `__USER_LABEL_PREFIX__` |
| The 386 two-operand `imul` for a 16-bit multiply with overflow | `i8086-large` | 3 | Both instruction selectors use the one-operand 8086 `imul` |
| "Do not know how to expand this operator's operand" for inline asm with `"+r,m"` and a far pointer | `i8086-large` | 14 | An operand with a far address uses its register alternative; the operand flags are 32-bit constants |
| A jump of more than 32 KiB in one function gave "value too large for field of 2 bytes" | `i8086-large` | 27 | 16-bit PC-relative displacements wrap in the 64 KiB segment |
| The test of `text_encoding::id` used the name `Macintosh`, a predefined macro | `ppc-macos9` | 1 | The test removes the macro first |
| Test programs at `-O0` were larger than DOS memory or a 64 KiB segment | `i8086-large` | approximately 105 | The job compiles the `i8086-large` tests with `-Os` |

## Failures that stay

These failures are not toolchain bugs, or the fix is not possible on the
target. The counts are from the first full run.

### Limits of the targets

- **16-bit `int` and `size_t` (`i8086-large`, approximately 300 tests).**
  Many tests and ABI checks expect `int` or `size_t` to be at least 32
  bits. Examples: constants that do not fit in 16 bits, `static_assert`
  on the size of a container, and `independent_bits_engine` with 32-bit
  results. A 16-bit target cannot change this.
- **Program size (`i8086-large`).** One function (a code section) must
  fit in one 64 KiB segment, and the data group (`DGROUP`) and the `CONST`
  segment must fit in 64 KiB. At `-Os`, inlining makes some large test
  functions too large (for example the `string_replace` tests).
- **Data area of 64 KiB (`m68k-cdi`, 19 tests).** OS-9 programs get to
  their data with a 16-bit offset from `a6`. A test with more than
  64 KiB of data and constants with addresses does not link.
- **Calls of more than 32 KiB (`m68k-cdi`, 57 tests).** On the 68000, an
  OS-9 module calls with a 16-bit PC-relative displacement. The linker
  adds a thunk for a call that is too far, but it cannot put a thunk in
  the middle of a function that is larger than 32 KiB. This occurs at
  `-O0` only.
- **`int` aligned to 2 bytes (`m68k-cdi`).** libc++'s `atomic_helpers.h`
  expects `int` to be aligned to its size and always lock-free. The m68k
  ABI aligns `int` to 2 bytes, and the 68000 has no compare-and-swap.
  With the atomic functions in the C library, these tests compile and
  then fail on a `static_assert` (approximately 54 tests). Before, they
  were expected failures, because they did not link.

### Limits of the test environment

- **Time and step limits (approximately 90 tests in total).** The
  random distribution tests (`rand.dist`) make millions of numbers. The
  emulators stop them at the time limit (emu2, os9run) or the step limit
  (simppc).
- **The filesystem test helper needs POSIX (82 tests on each target).**
  `filesystem_test_helper.h` makes sockets and symbolic links and uses
  `off64_t`. The DOS, OS-9 and classic Mac OS C libraries do not have
  them.
- **Death tests need `fork` (3 tests on each target that has them).**
- **C++ modules (2 tests on each target).** The job does not build the
  `std` and `std.compat` modules.

### Bugs to examine

These failures are possible bugs in the toolchain or the libraries. They
need more work.

- `i8086-large`: at `-Os`, `copy_if.pass.cpp` does not stop, and
  `copy_backward.pass.cpp` aborts. These pass at `-O0`. At `-O0`,
  `lcm.pass.cpp` fails an `assert` for `short` and `int`; it passes at
  `-O2`.
- `i8086-large`: 11 tests jump to data and stop on an opcode that emu2
  does not know (`0x63` to `0x67`, `0xFF`).
- `m68k-cdi`: 37 tests stop with a CPU exception or a bad memory access
  in os9run. At `-Os`, `deque/append_range.pass.cpp` corrupts the free
  list of `malloc` before its first allocation.
- `ppc-macos9`: 5 tests stop with a CPU exception or a bad memory access
  in simppc.
- All targets: the other run-time failures (approximately 100 on each
  target) are `assert` failures in single tests, for example in
  `fstream`, `codecvt` and `memory_resource`.
