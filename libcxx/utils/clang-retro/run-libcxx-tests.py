#!/usr/bin/env python3
# ===----------------------------------------------------------------------===##
#
# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# ===----------------------------------------------------------------------===##
"""Run the libc++ test suite against a clang-retro toolchain package.

The tests use the libc++ that is installed in the sysroots of the package.
Each test program runs in an emulator:

  i8086-large   16-bit DOS, large memory model, in emu2
  m68k-cdi      Philips CD-i (OS-9/68K), 68000, in os9run.py (unicorn)
  i386-msdos    32-bit DOS (DOS/32A), in DOSBox
  ppc-macos9    classic Mac OS on PowerPC, in simppc.py (unicorn)

Commands:

  run-libcxx-tests.py run --target T --package DIR --work DIR [PATHS...]
      Write a lit site configuration for T in the work directory, run lit
      on PATHS (default: the std and libcxx test directories) and write
      summary.json, summary.md and failures.txt in the work directory.

  run-libcxx-tests.py exec --target T --package DIR --execdir DIR -- PROG ARGS
      Run one test program in the emulator of T. lit calls this through
      the %{exec} substitution.

  run-libcxx-tests.py report SUMMARY.json...
      Write one Markdown table for the summary files of several targets.
"""

import argparse
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
LIBCXX = os.path.dirname(os.path.dirname(HERE))
MONOREPO = os.path.dirname(LIBCXX)
LIT = os.path.join(MONOREPO, "llvm", "utils", "lit", "lit.py")

# The lit result codes, in the order of the report columns.
COUNTED = ["PASS", "FAIL", "UNSUPPORTED", "XFAIL", "XPASS", "UNRESOLVED", "TIMEOUT"]
# The result codes that are failures.
FAILURES = ("FAIL", "XPASS", "UNRESOLVED", "TIMEOUT")


class SkipTarget(Exception):
    """The tests of a target cannot run with this package. The message
    tells why. The summary records the target as skipped."""


class Target:
    """A clang-retro target and the emulator that runs its programs.

    A subclass gives the clang configuration file, the compiler flags and
    the emulator command. The base class makes the lit configuration and
    runs the programs with a time limit.
    """

    name = ""
    description = ""
    # The clang configuration file in the bin folder of the package.
    clang_cfg = ""
    # The target triple, for the target=... feature of the tests.
    triple = ""
    # More compiler flags, for each compile and link.
    extra_flags = []
    # The sysroot folder in the package, and the folder of the libraries
    # with exceptions in it.
    sysroot = ""
    libdir = "lib"
    # Seconds that a test program can run in the emulator.
    timeout = 120

    # Make the target for a package that is in the folder "package".
    def __init__(self, package):
        self.package = os.path.abspath(package)
        self.bin = os.path.join(self.package, "bin")
        self.share = os.path.join(self.package, "share", "clang-retro")

    # Give the compiler flags that select the target, for %{flags}.
    def flags(self):
        cfg = os.path.join(self.bin, self.clang_cfg)
        return ["--config=" + cfg] + list(self.extra_flags)

    # Give the compiler flags that compile the tests, for %{compile_flags}.
    # The sysroots build C++ with -fno-exceptions -fno-rtti by default.
    # The tests use exceptions and RTTI, and the driver then links the
    # libraries that have them.
    def compile_flags(self):
        support = os.path.join(LIBCXX, "test", "support")
        return ["-fexceptions", "-frtti", "-I", support]

    # Make what the tests need before lit starts, in the folder "work".
    # The base class has nothing to make.
    def prepare(self, work):
        pass

    # Give the compiler that lit uses, for the "compiler" parameter.
    def compiler(self, work):
        return os.path.join(self.bin, "clang++")

    # Give the folders of the libc++ headers and libraries that the tests
    # use: (prefix, include folder, library folder).
    def install_dirs(self, work):
        root = os.path.join(self.package, self.sysroot)
        return (root, os.path.join(root, "include", "c++", "v1"),
                os.path.join(root, self.libdir))

    # Give the extra lit parameters for this target. The sysroots do not
    # have libc++experimental.a, so the tests of the experimental parts
    # are not run.
    def lit_params(self):
        return {"enable_experimental": False}

    # Give the command that runs "program" with "args" in the emulator.
    def command(self, program, args):
        raise NotImplementedError

    # Give the names of the tools that the emulator needs, for a check
    # before the tests start.
    def required_tools(self):
        return []

    # Run "program" in the folder "execdir" and give its exit status.
    # A program that does not stop in time fails with status 124.
    def run(self, execdir, program, args):
        argv = self.command(os.path.abspath(program), args)
        try:
            return subprocess.call(argv, cwd=execdir, timeout=self.timeout)
        except subprocess.TimeoutExpired:
            print(f"clang-retro: the program did not stop in {self.timeout} s",
                  file=sys.stderr)
            return 124


class Emu2Target(Target):
    """16-bit DOS in the large memory model, in emu2."""

    name = "i8086-large"
    description = "i8086, DOS, large model (emu2)"
    clang_cfg = "dos.cfg"
    triple = "i8086-pc-msdos"
    # At -O0 many test programs are larger than the 640 KB of DOS memory or a
    # 64 KB segment. -Os keeps them small, as real DOS programs are.
    extra_flags = ["-mcmodel=large", "-Os"]
    sysroot = "i8086-msdos"
    libdir = "lib/large/eh"

    # Give the emu2 command. EMU2 is the emu2 program.
    def command(self, program, args):
        return [os.environ.get("EMU2", "emu2"), program] + list(args)

    # Give the emu2 program.
    def required_tools(self):
        return [os.environ.get("EMU2", "emu2")]


class Os9Target(Target):
    """Philips CD-i (OS-9/68K) program modules for the 68000, in os9run.py."""

    name = "m68k-cdi"
    description = "m68k (68000), CD-i OS-9 (os9run)"
    clang_cfg = "cdi.cfg"
    triple = "m68k-unknown-cdi"
    sysroot = "m68k-cdi"
    libdir = "lib/eh"

    # Give the os9run.py command of the package.
    def command(self, program, args):
        os9run = os.path.join(self.share, "os9run.py")
        return [sys.executable, os9run, program] + list(args)


class DosboxTarget(Target):
    """32-bit DOS programs (DOS/32A), in DOSBox."""

    name = "i386-msdos"
    description = "i386, DOS/32A (DOSBox)"
    clang_cfg = "dos32.cfg"
    triple = "i386-pc-msdos"
    sysroot = "i386-msdos"

    # Give the dosbox-run.sh command of the package. DOSBOX is the DOSBox
    # program. dosbox-run.sh gives status 1 for each DOS exit code that is
    # not 0.
    def command(self, program, args):
        script = os.path.join(self.share, "dosbox-run.sh")
        return ["sh", script, program] + list(args)

    # Give the DOSBox program.
    def required_tools(self):
        return [os.environ.get("DOSBOX", "dosbox")]

    # Run the program with the DOSBox time limit a little before ours.
    def run(self, execdir, program, args):
        os.environ.setdefault("TIMEOUT", str(self.timeout - 5))
        return super().run(execdir, program, args)


class MacPpcTarget(Target):
    """Classic Mac OS applications for PowerPC, in simppc.py (unicorn).

    The classic Mac OS sysroot of mac-sdk has no libc++. prepare() builds
    libc++ and libc++abi from this source tree against the C library of
    the sysroot. The compiler is a script that compiles as clang++ does,
    and links with the macapp.py of the sysroot, which makes a PEF
    application. MAC_SYSROOT is the sysroot (default: sysroots/macos-classic
    in the package).
    """

    name = "ppc-macos9"
    description = "PowerPC, classic Mac OS (simppc)"
    triple = "powerpc-apple-macos9"
    # Steps (PowerPC instructions) and memory (KiB) for each program.
    steps = 2_000_000_000
    partition_kib = 16384

    # Make the target. The sysroot is MAC_SYSROOT, or the one in the package.
    def __init__(self, package):
        super().__init__(package)
        default = os.path.join(self.package, "sysroots", "macos-classic")
        self.mac = os.path.abspath(os.environ.get("MAC_SYSROOT", default))

    # Give the folders of the libc++ that prepare() builds in "work".
    def install_dirs(self, work):
        root = os.path.join(work, "libcxx-install")
        return (root, os.path.join(root, "include", "c++", "v1"),
                os.path.join(root, "lib"))

    # Give the compiler flags that select the target and the headers:
    # libc++, then the C library, then the Toolbox headers.
    def target_flags(self, work):
        _, include, _ = self.install_dirs(work)
        return ["--target=" + self.triple, "-nostdinc++",
                "-isystem", include,
                "-isystem", os.path.join(self.mac, "lib", "include"),
                "-I", os.path.join(self.mac, "include")]

    # Give the flags for %{flags}. The compiler script adds the target
    # flags, so that the checks of lit that run the compiler get them too.
    def flags(self):
        return []

    # Give the compiler script that lit uses.
    def compiler(self, work):
        return os.path.join(work, "bin", "clang++")

    # Build libc++ and libc++abi for the sysroot into work/libcxx-install,
    # and write the compiler script. A second run uses the libraries that
    # are there.
    def prepare(self, work):
        simppc = os.path.join(self.mac, "tools", "simppc.py")
        if not os.path.exists(simppc):
            raise SkipTarget(f"no classic Mac OS sysroot in {self.mac}")
        # Without --exit-status every program gives status 0, and a test
        # that fails would pass.
        with open(simppc, encoding="utf-8") as f:
            if "--exit-status" not in f.read():
                raise SkipTarget("the simppc.py of the sysroot has no "
                                 "--exit-status (mac-sdk is too old)")
        script = self.compiler(work)
        os.makedirs(os.path.dirname(script), exist_ok=True)
        with open(script, "w", encoding="utf-8") as f:
            f.write("#!/bin/sh\nexport MAC_SYSROOT=" + shlex.quote(self.mac) +
                    "\nexec " + shlex.join(
                [sys.executable, os.path.abspath(__file__), "cxx",
                 "--target", self.name, "--package", self.package,
                 "--work", work]) + ' -- "$@"\n')
        os.chmod(script, 0o755)
        _, include, lib = self.install_dirs(work)
        if os.path.exists(os.path.join(lib, "libc++abi.a")):
            return
        build = os.path.join(work, "libcxx-build")
        flags = " ".join(["--target=" + self.triple, "-ffunction-sections",
                          "-fdata-sections", "-isystem",
                          os.path.join(self.mac, "lib", "include"),
                          "-I", os.path.join(self.mac, "include")])
        cmake = [
            "cmake", "-G", "Ninja", "-S", os.path.join(MONOREPO, "runtimes"),
            "-B", build,
            "-DLLVM_ENABLE_RUNTIMES=libcxx;libcxxabi",
            "-DCMAKE_SYSTEM_NAME=Generic", "-DCMAKE_BUILD_TYPE=MinSizeRel",
            "-DCMAKE_C_COMPILER=" + os.path.join(self.bin, "clang"),
            "-DCMAKE_CXX_COMPILER=" + os.path.join(self.bin, "clang++"),
            "-DCMAKE_ASM_COMPILER=" + os.path.join(self.bin, "clang"),
            "-DCMAKE_C_COMPILER_TARGET=" + self.triple,
            "-DCMAKE_CXX_COMPILER_TARGET=" + self.triple,
            "-DCMAKE_ASM_COMPILER_TARGET=" + self.triple,
            "-DCMAKE_C_FLAGS=" + flags,
            "-DCMAKE_CXX_FLAGS=" + flags + " -D_GNU_SOURCE",
            "-DCMAKE_AR=" + os.path.join(self.bin, "llvm-ar"),
            "-DCMAKE_RANLIB=" + os.path.join(self.bin, "llvm-ranlib"),
            "-DCMAKE_NM=" + os.path.join(self.bin, "llvm-nm"),
            "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY",
            "-DCMAKE_INSTALL_PREFIX=" + os.path.join(work, "libcxx-install"),
            "-DLIBCXX_ENABLE_SHARED=OFF", "-DLIBCXX_ENABLE_EXCEPTIONS=ON",
            "-DLIBCXX_ENABLE_RTTI=ON", "-DLIBCXX_ENABLE_THREADS=OFF",
            "-DLIBCXX_ENABLE_MONOTONIC_CLOCK=OFF",
            "-DLIBCXX_ENABLE_LOCALIZATION=ON",
            "-DLIBCXX_ENABLE_WIDE_CHARACTERS=ON", "-DLIBCXX_ENABLE_UNICODE=ON",
            "-DLIBCXX_ENABLE_FILESYSTEM=ON", "-DLIBCXX_ENABLE_RANDOM_DEVICE=OFF",
            "-DLIBCXX_ENABLE_TIME_ZONE_DATABASE=OFF",
            "-DLIBCXX_INCLUDE_BENCHMARKS=OFF", "-DLIBCXX_INCLUDE_TESTS=OFF",
            "-DLIBCXX_USE_COMPILER_RT=OFF", "-DLIBCXX_CXX_ABI=libcxxabi",
            "-DRUNTIMES_USE_LIBC=picolibc",
            "-DLIBCXXABI_ENABLE_SHARED=OFF", "-DLIBCXXABI_ENABLE_EXCEPTIONS=ON",
            "-DLIBCXXABI_ENABLE_THREADS=OFF", "-DLIBCXXABI_BAREMETAL=ON",
            "-DLIBCXXABI_NON_DEMANGLING_TERMINATE=ON",
            "-DLIBCXXABI_USE_LLVM_UNWINDER=OFF",
            "-DLIBCXXABI_USE_COMPILER_RT=OFF", "-DLIBCXXABI_INCLUDE_TESTS=OFF",
        ]
        log = os.path.join(work, "libcxx-build.log")
        with open(log, "w", encoding="utf-8") as f:
            for cmd in (cmake, ["ninja", "-C", build, "install-cxx",
                                "install-cxxabi"]):
                if subprocess.call(cmd, stdout=f, stderr=subprocess.STDOUT):
                    sys.exit(f"run-libcxx-tests.py: the libc++ build failed; see {log}")

    # Compile and link as clang++ does, with the arguments "argv". A link
    # compiles each source to an object, then macapp.py links the objects
    # with libc++, libc++abi, the unwinder of the sysroot and the C library.
    def cxx(self, work, argv):
        clangxx = [os.path.join(self.bin, "clang++")] + self.target_flags(work)
        no_link = {"-c", "-S", "-E", "-fsyntax-only", "-M", "-MM"}
        out = None
        if "-o" in argv:
            out = argv[argv.index("-o") + 1]
        if no_link & set(argv) or out is None or "-###" in argv or "-v" in argv:
            return subprocess.call(clangxx + argv)
        sources, flags, skip = [], [], False
        for i, arg in enumerate(argv):
            if skip:
                skip = False
                continue
            if arg == "-o":
                skip = True
            elif arg.startswith("-l") or arg.startswith("-L") or \
                    arg.startswith("-Wl,") or arg in ("-nostdlib++", "-static"):
                continue
            elif not arg.startswith("-") and \
                    os.path.splitext(arg)[1] in (".cpp", ".cc", ".c", ".o", ".a") \
                    and argv[i - 1] not in ("-I", "-isystem", "-include", "-x"):
                sources.append(arg)
            else:
                flags.append(arg)
        _, _, lib = self.install_dirs(work)
        with tempfile.TemporaryDirectory() as tmp:
            objs = []
            for n, src in enumerate(sources):
                if src.endswith((".o", ".a")):
                    objs.append(src)
                    continue
                obj = os.path.join(tmp, f"{n}.o")
                status = subprocess.call(clangxx + flags + ["-c", src, "-o", obj])
                if status:
                    return status
                objs.append(obj)
            objs += [os.path.join(lib, "libc++.a"), os.path.join(lib, "libc++abi.a"),
                     os.path.join(self.mac, "lib", "ppc", "libunwind.a")]
            env = dict(os.environ, CLANG=os.path.join(self.bin, "clang"))
            macapp = os.path.join(self.mac, "tools", "macapp.py")
            return subprocess.call(
                [sys.executable, macapp, "--cpu", "ppc", "--size",
                 str(self.partition_kib), "-o", out] + objs,
                env=env, stdout=subprocess.DEVNULL)

    # Give the simppc.py command of the sysroot. --exit-status gives the
    # status of _exit; --files prints the output files of the program.
    def command(self, program, args):
        simppc = os.path.join(self.mac, "tools", "simppc.py")
        return [sys.executable, simppc, "--exit-status", "--files",
                "--steps", str(self.steps), program]


TARGETS = {t.name: t for t in (Emu2Target, Os9Target, DosboxTarget, MacPpcTarget)}


# Write the lit site configuration for "target" in "work" and give its path.
# It does the work of CMake for an installed libc++: the headers and the
# libraries are the ones in the sysroot of the package.
def write_site_config(target, work):
    clangxx = target.compiler(work)
    root, include, libdir = target.install_dirs(work)
    exec_cmd = [sys.executable, os.path.abspath(__file__), "exec",
                "--target", target.name, "--package", target.package]
    lines = [
        "# Generated by run-libcxx-tests.py. Do not edit.",
        "import os, shlex, site, sys",
        f"site.addsitedir({os.path.join(LIBCXX, 'utils')!r})",
        "import libcxx.test.format, libcxx.test.params, libcxx.test.config",
        "import libcxx.test.features",
        f"config.name = {('clang-retro-' + target.name)!r}",
        f"config.test_source_root = {os.path.join(LIBCXX, 'test')!r}",
        "config.test_format = libcxx.test.format.CxxStandardLibraryTest()",
        "config.recursiveExpansionLimit = 10",
        f"config.test_exec_root = {os.path.join(work, 'test')!r}",
        f"config.substitutions.append(('%{{libcxx-dir}}', {LIBCXX!r}))",
        "config.substitutions.append(('%{python}', shlex.quote(sys.executable)))",
        f"config.substitutions.append(('%{{bin-dir}}', {work!r}))",
        f"config.substitutions.append(('%{{flags}}', {shlex.join(target.flags())!r}))",
        "config.substitutions.append(('%{compile_flags}', "
        f"{shlex.join(target.compile_flags())!r}))",
        "config.substitutions.append(('%{link_flags}', ''))",
        f"config.substitutions.append(('%{{install-prefix}}', {root!r}))",
        f"config.substitutions.append(('%{{include-dir}}', {include!r}))",
        f"config.substitutions.append(('%{{target-include-dir}}', {include!r}))",
        f"config.substitutions.append(('%{{lib-dir}}', {libdir!r}))",
        f"config.substitutions.append(('%{{module-dir}}', {os.path.join(root, 'share', 'libc++', 'v1')!r}))",
        f"config.substitutions.append(('%{{test-tools-dir}}', {os.path.join(work, 'test-tools')!r}))",
        "config.substitutions.append(('%{exec}', '%{executor} --execdir %{temp} --'))",
    ]
    params = {
        "compiler": clangxx,
        "target_triple": target.triple,
        "executor": shlex.join(exec_cmd),
    }
    params.update(target.lit_params())
    for key, value in params.items():
        lines.append(f"config.{key} = {value!r}")
    lines += [
        "libcxx.test.config.configure(",
        "    libcxx.test.params.DEFAULT_PARAMETERS,",
        "    libcxx.test.features.DEFAULT_FEATURES,",
        "    config, lit_config)",
    ]
    path = os.path.join(work, "lit.site.cfg")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    return path


# Count the lit results in "results" (lit's JSON report) by result code.
# Give the counts and the names of the tests that failed.
def count_results(results):
    counts = {code: 0 for code in COUNTED}
    failed = []
    for test in results.get("tests", []):
        code = test["code"]
        counts[code] = counts.get(code, 0) + 1
        if code in FAILURES:
            failed.append(f"{code}: {test['name']}")
    return counts, sorted(failed)


# Give the number of tests that lit found, from the "-- Testing: N tests"
# line of its output, or None if there is no such line.
def discovered_tests(output):
    m = re.search(r"-- Testing: (\d+) tests", output)
    return int(m.group(1)) if m else None


# Run lit for the "run" command, and write the summary files.
def cmd_run(args):
    target = TARGETS[args.target](args.package)
    for tool in target.required_tools():
        if not shutil.which(tool):
            sys.exit(f"run-libcxx-tests.py: {tool} is not found")
    work = os.path.abspath(args.work)
    os.makedirs(work, exist_ok=True)
    try:
        target.prepare(work)
    except SkipTarget as e:
        print(f"run-libcxx-tests.py: {target.name} skipped: {e}")
        write_summary(work, {"target": target.name,
                             "description": target.description,
                             "std": args.std, "skipped": str(e)}, [])
        return 0
    site_cfg = write_site_config(target, work)
    results_json = os.path.join(work, "results.json")
    paths = args.paths or [os.path.join(LIBCXX, "test", "std"),
                           os.path.join(LIBCXX, "test", "libcxx")]
    lit_cmd = [sys.executable, os.path.abspath(__file__), "lit", site_cfg,
               "-sv", "--no-progress-bar",
               "--param", f"std={args.std}", "-o", results_json,
               "-j", str(args.jobs or os.cpu_count() or 1)]
    if args.max_time:
        lit_cmd += ["--max-time", str(args.max_time)]
    if args.filter:
        lit_cmd += ["--filter", args.filter]
    lit_cmd += paths
    env = dict(os.environ)
    log_path = os.path.join(work, "lit.log")
    with open(log_path, "w", encoding="utf-8") as log:
        proc = subprocess.Popen(lit_cmd, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True)
        tail = []
        for line in proc.stdout:
            log.write(line)
            if line.startswith(("PASS:", "FAIL:", "UNSUPPORTED:", "XFAIL:",
                                "XPASS:", "UNRESOLVED:", "TIMEOUT:")):
                continue
            tail.append(line)
            tail = tail[-200:]
            sys.stdout.write(line)
        proc.wait()
    results = {}
    if os.path.exists(results_json):
        with open(results_json, encoding="utf-8") as f:
            results = json.load(f)
    counts, failed = count_results(results)
    with open(log_path, encoding="utf-8") as f:
        found = discovered_tests(f.read())
    run = sum(counts.values())
    summary = {
        "target": target.name,
        "description": target.description,
        "std": args.std,
        "discovered": found,
        "not_run": (found - run) if found is not None else None,
        "counts": counts,
        "elapsed": results.get("elapsed"),
        "lit_status": proc.returncode,
    }
    write_summary(work, summary, failed)
    # A failed test is a result, not an error of this script. Only a lit
    # run that gave no results is an error.
    return 0 if results else 1


# Compile and link for the "cxx" command (the compiler script of targets
# that do not link with clang++).
def cmd_cxx(args):
    target = TARGETS[args.target](args.package)
    argv = list(args.args)
    if argv and argv[0] == "--":
        argv = argv[1:]
    return target.cxx(os.path.abspath(args.work), argv)


# Run lit for the "lit" command, as llvm-lit does: the lit.cfg.py of the
# libc++ tests loads the site configuration "site_cfg" in its place.
def cmd_lit(args):
    sys.path.insert(0, os.path.dirname(LIT))
    import lit.main

    lit_cfg = os.path.normcase(os.path.join(LIBCXX, "test", "lit.cfg.py"))
    sys.argv = [LIT] + list(args.lit_args)
    lit.main.main({"config_map": {lit_cfg: os.path.normpath(args.site_cfg)}})
    return 0


# Write summary.json, summary.md and failures.txt in "work", and print the
# Markdown table.
def write_summary(work, summary, failed):
    with open(os.path.join(work, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=2)
        f.write("\n")
    with open(os.path.join(work, "failures.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(failed) + ("\n" if failed else ""))
    table = markdown_table([summary])
    with open(os.path.join(work, "summary.md"), "w", encoding="utf-8") as f:
        f.write(table)
    print(table)


# Run one program for the "exec" command, and give its exit status.
def cmd_exec(args):
    target = TARGETS[args.target](args.package)
    command = list(args.command)
    if command and command[0] == "--":
        command = command[1:]
    if not command:
        sys.exit("run-libcxx-tests.py exec: no program")
    return target.run(args.execdir, command[0], command[1:])


# Give a Markdown table with one line for each summary in "summaries".
def markdown_table(summaries):
    head = ["Target", "Std"] + [c.title() for c in COUNTED] + ["Not run", "Pass rate"]
    lines = ["| " + " | ".join(head) + " |",
             "|" + "---|" * len(head)]
    for s in summaries:
        if s.get("skipped"):
            row = [s["description"], s["std"], "skipped: " + s["skipped"]] + \
                [""] * (len(head) - 3)
            lines.append("| " + " | ".join(row) + " |")
            continue
        c = s["counts"]
        ran = c["PASS"] + c["FAIL"] + c["XFAIL"] + c["XPASS"] + \
            c["UNRESOLVED"] + c["TIMEOUT"]
        rate = f"{100.0 * (c['PASS'] + c['XFAIL']) / ran:.1f} %" if ran else "-"
        not_run = s.get("not_run")
        row = [s["description"], s["std"]] + [str(c[k]) for k in COUNTED] + \
            ["-" if not_run is None else str(not_run), rate]
        lines.append("| " + " | ".join(row) + " |")
    return "\n".join(lines) + "\n"


# Write one Markdown table for the "report" command.
def cmd_report(args):
    summaries = []
    for path in args.summaries:
        with open(path, encoding="utf-8") as f:
            summaries.append(json.load(f))
    summaries.sort(key=lambda s: s["target"])
    sys.stdout.write(markdown_table(summaries))
    return 0


# Read the command line and run the command.
def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="cmd", required=True)

    run = sub.add_parser("run", help="run the tests for one target")
    run.add_argument("--target", required=True, choices=sorted(TARGETS))
    run.add_argument("--package", required=True)
    run.add_argument("--work", required=True)
    run.add_argument("--std", default="c++26")
    run.add_argument("--jobs", type=int)
    run.add_argument("--max-time", type=int,
                     help="stop starting tests after this many seconds")
    run.add_argument("--filter", help="run only the tests that match this regex")
    run.add_argument("paths", nargs="*")
    run.set_defaults(func=cmd_run)

    ex = sub.add_parser("exec", help="run one test program (for lit)")
    ex.add_argument("--target", required=True, choices=sorted(TARGETS))
    ex.add_argument("--package", required=True)
    ex.add_argument("--execdir", required=True)
    ex.add_argument("command", nargs=argparse.REMAINDER)
    ex.set_defaults(func=cmd_exec)

    cx = sub.add_parser("cxx", help="compile and link (the compiler script)")
    cx.add_argument("--target", required=True, choices=sorted(TARGETS))
    cx.add_argument("--package", required=True)
    cx.add_argument("--work", required=True)
    cx.add_argument("args", nargs=argparse.REMAINDER)
    cx.set_defaults(func=cmd_cxx)

    li = sub.add_parser("lit", help="run lit with a site configuration")
    li.add_argument("site_cfg")
    li.add_argument("lit_args", nargs=argparse.REMAINDER)
    li.set_defaults(func=cmd_lit)

    rep = sub.add_parser("report", help="one table for several targets")
    rep.add_argument("summaries", nargs="+")
    rep.set_defaults(func=cmd_report)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
