#!/bin/sh
# Configure and build a clang-retro LLVM development tree.
#
#   llvm/utils/clang-retro/dev-build.sh [NINJA-TARGET...]
#
# This build is for work on the compiler and for its lit tests. It is not
# the build that the toolchain packages use (clang-retro/toolchain
# packaging/build-llvm.sh). It has these settings:
#
#   - Release with assertions, and no debug information.
#   - Static libraries. With lld they relink faster after a small change
#     than shared libraries do.
#   - clang, lld and ccache. ccache keeps the objects of earlier builds.
#   - No precompiled headers. A precompiled header holds the paths of its
#     checkout, so ccache cannot use the objects that it made in a different
#     checkout. Without them, the cache of main gives nearly all the objects.
#   - No static analyzer in clang. The compiler work and its tests do not
#     use it.
#   - All the targets of the toolchain package.
#
# Before the first build, the script downloads the compiler cache of the
# latest main commit (the llvm-devcache release, which
# .github/workflows/clang-retro-devcache.yml fills). Thus a new checkout
# compiles only the files that are different from main. The cache works
# only on a Linux host with the same clang, libstdc++ and clang runtime
# headers as CI (Ubuntu 24.04: clang 18, GCC 13 and libclang-rt-18-dev).
# The script turns off LLVM's optional libraries (zlib, LZMA and others),
# so that the generated config headers do not depend on what is installed.
#
# With no NINJA-TARGET, the script builds DEV_TOOLS: clang, lld, llc, opt,
# llvm-mc, the object tools and the lit test tools.
#
# Environment:
#   LLVM_SRC   clang-retro/llvm checkout (default: the checkout that has
#              this script)
#   BUILD      build directory (default: $LLVM_SRC/build-dev)
#   TARGETS    LLVM_TARGETS_TO_BUILD (default: the toolchain targets)
#   EXPERIMENTAL_TARGETS
#              LLVM_EXPERIMENTAL_TARGETS_TO_BUILD (default: the
#              experimental targets of this checkout that the toolchain
#              uses)
#   SHARED     0 (default) for static libraries, 1 for shared libraries
#   PCH        0 (default) for no precompiled headers, 1 to use them
#   JOBS       parallel jobs (default: nproc)
#   CCACHE_DIR compiler cache (default: ~/.cache/clang-retro-ccache)
#   SEED       1 (default) to download the cache of main when CCACHE_DIR
#              is empty, 2 to add it to CCACHE_DIR always (after main
#              changed a lot), 0 to never download it
#   CMAKE      cmake 3.31 or later (default: cmake)
#   GCC_DIR    the GCC installation whose libstdc++ clang uses (default:
#              /usr/lib/gcc/x86_64-linux-gnu/13 when it exists). CI has
#              more than one GCC, and clang takes the newest, so the script
#              names one. Set it empty to let clang select.
set -e

# Locate the source tree and set the defaults.
here=$(cd "$(dirname "$0")" && pwd)
LLVM_SRC=${LLVM_SRC:-$(cd "$here/../../.." && pwd)}
BUILD=${BUILD:-$LLVM_SRC/build-dev}
TARGETS=${TARGETS-X86;PowerPC;Mips;Sparc;ARM;AArch64}
SHARED=${SHARED:-0}
PCH=${PCH:-0}
JOBS=${JOBS:-$(nproc)}
SEED=${SEED:-1}
CMAKE=${CMAKE:-cmake}
SEED_URL=${SEED_URL:-https://github.com/clang-retro/llvm/releases/download/llvm-devcache/ccache-dev-linux.tar.zst}
DEV_TOOLS="clang lld llc opt llvm-mc llvm-objdump llvm-readobj llvm-readelf
  llvm-objcopy llvm-nm llvm-ar llvm-dlltool llvm-lib llvm-config obj2yaml
  yaml2obj FileCheck not count split-file"

# The cache settings must be the same in CI and in local builds, because
# the hash of each object includes them. BASEDIR makes the paths in the
# hash relative to the checkout, so that a checkout in a different
# directory gets the same hashes. The compiler is compared by its version
# text, not by its file, because the runner images and Ubuntu can have
# different builds of the same clang.
export CCACHE_DIR=${CCACHE_DIR:-$HOME/.cache/clang-retro-ccache}
export CCACHE_BASEDIR=$LLVM_SRC
export CCACHE_COMPILERCHECK='%compiler% --version'
export CCACHE_DEPEND=1
export CCACHE_SLOPPINESS=pch_defines,time_macros,include_file_mtime,include_file_ctime
export CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-5G}
export CCACHE_COMPRESSLEVEL=${CCACHE_COMPRESSLEVEL:-3}
# ccache puts the locale in the hash, because it changes the compiler's
# messages. GitHub's runners set LANG=C.UTF-8.
unset LC_ALL LC_CTYPE LC_MESSAGES
export LANG=C.UTF-8

# experimental_targets
#   Print the experimental targets of the toolchain that this checkout has.
experimental_targets() {
  list=
  for t in M68k Z80 MOS IA64 SuperH Alpha; do
    [ -d "$LLVM_SRC/llvm/lib/Target/$t" ] && list="$list${list:+;}$t"
  done
  echo "$list"
}

# download_parts URL
#   Write the parts URL.00, URL.01 and so on to stdout, in sequence, until a
#   part is not found. Fail when there is no URL.00.
download_parts() {
  curl -sSfL --retry 3 "$1.00" || return 1
  i=1
  while :; do
    part=$(printf '%s.%02d' "$1" "$i")
    curl -sSfL --retry 3 "$part" 2>/dev/null || break
    i=$((i + 1))
  done
}

# seed_cache
#   Download the cache of the latest main commit into CCACHE_DIR: when it
#   is empty (SEED=1), or always (SEED=2). The objects have content hashes
#   as names, so the files of main can go next to the files of earlier
#   builds. A failed download is not an error: the build is then cold.
seed_cache() {
  case $SEED in
  1) [ -z "$(ls -A "$CCACHE_DIR" 2>/dev/null)" ] || return 0 ;;
  2) ;;
  *) return 0 ;;
  esac
  mkdir -p "$CCACHE_DIR"
  echo "Downloading the compiler cache of main: $SEED_URL.*"
  if download_parts "$SEED_URL" | tar -C "$CCACHE_DIR" --zstd -xf -; then
    ccache -s | sed -n '/Cache size/p'
  else
    echo "No compiler cache of main. This build compiles every file."
  fi
}

for tool in ccache zstd curl ninja; do
  command -v $tool >/dev/null || { echo "dev-build.sh: install $tool" >&2; exit 1; }
done
if [ -z "${GCC_DIR+x}" ] && [ -d /usr/lib/gcc/x86_64-linux-gnu/13 ]; then
  GCC_DIR=/usr/lib/gcc/x86_64-linux-gnu/13
fi
gcc_flag=${GCC_DIR:+--gcc-install-dir=$GCC_DIR}
# LLVM's headers use the sanitizer headers of clang when they exist. CI has
# them, so without them every object is different from the cache of main.
if [ "$SEED" != 0 ] && [ ! -f "$(clang -print-resource-dir)/include/sanitizer/tsan_interface.h" ]; then
  echo "dev-build.sh: warning: install libclang-rt-18-dev, or the cache of main gives no objects" >&2
fi
EXPERIMENTAL_TARGETS=${EXPERIMENTAL_TARGETS-$(experimental_targets)}
seed_cache

# Configure only once. A changed setting needs a new BUILD directory, or
# a cmake run of your own.
if [ ! -f "$BUILD/build.ninja" ]; then
  "$CMAKE" -G Ninja -S "$LLVM_SRC/llvm" -B "$BUILD" \
    -DCMAKE_BUILD_TYPE=Release \
    -DLLVM_ENABLE_ASSERTIONS=ON \
    -DBUILD_SHARED_LIBS="$( [ "$SHARED" = 1 ] && echo ON || echo OFF )" \
    -DCMAKE_DISABLE_PRECOMPILE_HEADERS="$( [ "$PCH" = 1 ] && echo OFF || echo ON )" \
    -DLLVM_ENABLE_PROJECTS="clang;lld" \
    -DLLVM_TARGETS_TO_BUILD="$TARGETS" \
    -DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD="$EXPERIMENTAL_TARGETS" \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_C_FLAGS="$gcc_flag" -DCMAKE_CXX_FLAGS="$gcc_flag" \
    -DLLVM_USE_LINKER=lld \
    -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF \
    -DLLVM_INCLUDE_DOCS=OFF -DCLANG_ENABLE_CIR=OFF \
    -DCLANG_ENABLE_STATIC_ANALYZER=OFF \
    -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF \
    -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_TERMINFO=OFF \
    -DLLVM_ENABLE_Z3_SOLVER=OFF -DLLVM_ENABLE_CURL=OFF \
    -DLLVM_ENABLE_HTTPLIB=OFF -DLLVM_ENABLE_FFI=OFF -DLLVM_ENABLE_LZMA=OFF \
    -DLLVM_ENABLE_BINDINGS=OFF -DLLVM_ENABLE_LIBPFM=OFF \
    -DLLVM_PARALLEL_LINK_JOBS=2
fi

# shellcheck disable=SC2086
ninja -C "$BUILD" -j"$JOBS" ${*:-$DEV_TOOLS}
ccache -s | sed -n '/Hits/,/Misses/p'
echo "Tools in $BUILD/bin. Run the tests with $BUILD/bin/llvm-lit."
