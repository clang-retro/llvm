# libc++ tests in emulators

The workflow `.github/workflows/clang-retro-libcxx-nightly.yml` runs the
libc++ test suite (`libcxx/test/std` and `libcxx/test/libcxx`) with
`-std=c++26` each night. Each test program runs in an emulator.

## Targets

| Target | System | Emulator | libc++ |
|---|---|---|---|
| `i8086-large` | 16-bit DOS, large memory model | emu2 | the sysroot (`i8086-msdos/lib/large/eh`) |
| `m68k-cdi` | Philips CD-i (OS-9/68K), 68000 | `os9run.py` (unicorn) | the sysroot (`m68k-cdi/lib/eh`) |
| `i386-msdos` | 32-bit DOS (DOS/32A) | DOSBox | the sysroot (`i386-msdos/lib`) |
| `ppc-macos9` | classic Mac OS, PowerPC | `simppc.py` of mac-sdk (unicorn) | built by the job |

The tests use the libc++ that the toolchain package gives to users. The
sysroot of the classic Mac OS has libstdc++, not libc++. For
`ppc-macos9`, the job builds libc++ and libc++abi from this source tree
against the C library of the sysroot, and links each test with mac-sdk's
`macapp.py`.

The tests compile with `-fexceptions -frtti`, so the driver links the
libraries that have exceptions. The sysroots have no
`libc++experimental.a`, so the job sets `enable_experimental=False`.

## Where the toolchain comes from

The job does not build LLVM. It takes the `clang-retro-linux-x86_64`
artifact of the latest successful `clang-retro toolchain` run on `main`.
For `ppc-macos9`, it also takes the `sysroots-macos-classic` artifact of
that run.

## When it runs

- Each night at 06:17 UTC, the full suite for each target.
- By hand (`workflow_dispatch`): you can give lit paths under
  `libcxx/test` and a standard (default `c++26`).
- On a pull request, only when the pull request changes the workflow or
  `libcxx/utils/clang-retro/`. Then it runs only
  `std/containers/sequences/vector` and `std/utilities/optional`.

A job stops starting tests after 5 h 20 min (`--max-time`). The tests
that did not start are in the "Not run" column.

## Results

A failed test does not fail the job. The job fails only when lit gives
no results.

- The job summary of each target, and of the `Report` job, has a table:
  pass, fail, unsupported, expected failure (xfail), unexpected pass
  (xpass), unresolved and timeout counts, and the pass rate. The pass
  rate is (pass + xfail) / (all tests that ran, without unsupported).
- The `libcxx-results-TARGET` artifact has `summary.json`,
  `failures.txt` (one line for each failed test), `results.json.xz`
  (lit's JSON report, with the output of each test) and `lit.log.xz`.

When a target cannot run with the package, the table shows it as
skipped, with the reason. For example, `ppc-macos9` needs a mac-sdk with
`simppc.py --exit-status`.

## Exit status

lit uses the exit status of each program.

- emu2 and `os9run.py` give the exit status of the program.
- `dosbox-run.sh` gives 1 when the DOS exit code is not 0.
- Mac OS has no exit status. mac-sdk's `_exit` writes the status to
  `ApplScratch` (`0x0A78`), and `simppc.py --exit-status` exits with
  it. Without this option, a failed test would pass, so the job skips
  `ppc-macos9` when the sysroot does not have it.

A program that runs longer than 120 seconds is stopped. It fails with
status 124.

## Run the tests on your computer

You need the toolchain package, Python 3, and the emulator of the
target. For `ppc-macos9`, you also need CMake 3.31 or later, Ninja and
the classic Mac OS sysroot (`MAC_SYSROOT`).

```sh
EMU2=/path/to/emu2 \
python3 libcxx/utils/clang-retro/run-libcxx-tests.py run \
  --target i8086-large --package /path/to/clang-retro-linux-x86_64 \
  --work work-i8086 --std c++26 \
  "$PWD/libcxx/test/std/containers/sequences/vector"
```

Without paths, the script runs all of `libcxx/test/std` and
`libcxx/test/libcxx`. The script writes `summary.md`, `summary.json`,
`failures.txt`, `results.json` and `lit.log` in the work folder.
`run-libcxx-tests.py report work-*/summary.json` writes one table for
several targets.

## Gaps that the first runs found

The first sample runs found four toolchain problems: OMF had no weak
definitions (`i8086-large`), code segments could go over 64 KiB after
JWlink dropped duplicate COMDATs (`i8086-large`), the unwind tables used
the 64 KiB OS-9 data area (`m68k-cdi`), and the `Macintosh` macro broke
`<text_encoding>` (`ppc-macos9`). Each has a fix.

For the results of the first full run, the fixes that came from it, and
the failures that stay, see
[libc++ tests: results and known limits](libcxx-tests-results.md).
