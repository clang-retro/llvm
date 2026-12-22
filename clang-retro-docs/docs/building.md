# Building

## The toolchain package

The [clang-retro toolchain
package](https://clang-retro.github.io/toolchain/toolchain/) has a build of
this repository with every sysroot. Its nightly release is rebuilt from
`main` here.

## Building the fork for development

Use `llvm/utils/clang-retro/dev-build.sh` to work on the compiler. It
builds clang, lld, llc, opt, llvm-mc, the object tools and the lit test
tools, with all the targets of the toolchain package:

```sh
sudo apt-get install ninja-build ccache clang lld zstd libclang-rt-18-dev
pip install --user 'cmake>=3.31'
llvm/utils/clang-retro/dev-build.sh            # the tools in build-dev/bin
build-dev/bin/llvm-lit -sv llvm/test/CodeGen/SuperH
llvm/utils/clang-retro/dev-build.sh llc        # only llc
```

Before the first build, the script downloads the compiler cache of the
latest `main` commit. Thus a new checkout compiles only the files that
are different from `main`. Each push to `main` updates this cache (the
`llvm-devcache` release).

On a computer with 4 cores:

| Build | Time |
| --- | --- |
| A new checkout of `main`, with the cache of `main` | 1 minute |
| A new checkout, with no cache, with precompiled headers | 32 minutes |
| A new checkout, with no cache, with no precompiled headers | about 59 minutes |
| A change to one file, then the tools again | 2 to 12 seconds |

The last row was measured with precompiled headers.

The cache works only on a Linux host with the same clang, libstdc++ and
clang runtime headers as CI (Ubuntu 24.04: clang 18, GCC 13 and
`libclang-rt-18-dev`). The script sets the locale and turns off the
optional libraries of LLVM, because both change the hash of each object. On other hosts, the first build compiles every file,
and later builds use the local cache.

The script has these settings:

- Release with assertions, and no debug information.
- Static libraries. With lld, a small change relinks the tools faster than
  with shared libraries (`BUILD_SHARED_LIBS`).
- No precompiled headers. A precompiled header holds the paths of its
  checkout, so ccache cannot use the objects that it made in a different
  checkout. With precompiled headers, the cache of `main` gives only two
  thirds of the objects, and a new checkout takes 16 minutes.
- No static analyzer in clang.
- `-O3`. With `-O2` or `-O1`, the compiler files compile in the same time.

The comments at the start of the script give its options (environment
variables), for example `SHARED=1` or `PCH=1`. To get the new cache of
`main` after `main` changed a lot, run the script with `SEED=2`.

## Building the fork for a package

clang-retro/toolchain's
[`packaging/build-llvm.sh`](https://github.com/clang-retro/toolchain/blob/main/packaging/build-llvm.sh)
is the script the packages are built with, for Linux and (cross-built
with MinGW) Windows hosts. Then build the sysroots as each SDK describes,
or all of them with toolchain's `packaging/build-sysroot.sh`.

## CI

`.github/workflows/clang-retro-toolchain.yml` builds the toolchain package
with each pull request's commit and runs its smoke test on every target,
using the toolchain workflow of clang-retro/toolchain. A push to `main` builds both hosts and
publishes the LLVM tools in the `llvm-prebuilt` release, where the
toolchain workflows of clang-retro/toolchain and picolibc find them instead of
building LLVM again.

`.github/workflows/clang-retro-libcxx-nightly.yml` runs the libc++ test
suite with `-std=c++26` each night, against the toolchain package of the
latest `main`, with the test programs in emulators: 16-bit DOS (large
model), the CD-i (68000), 32-bit DOS and the classic Mac OS on PowerPC.
It is not part of the checks of a pull request. See
[libc++ tests in emulators](libcxx-tests.md).

`.github/workflows/clang-retro-devcache.yml` builds the tree of
`dev-build.sh` for each push to `main`, and publishes its compiler cache
in the `llvm-devcache` release.

## Tests

The fork's changes come with lit tests next to upstream's, under
`llvm/test` and `clang/test`; run them with `ninja check-llvm` and
`ninja check-clang` as usual.
