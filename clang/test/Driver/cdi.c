// Driver defaults for OS-9/68K and CD-RTOS (Philips CD-i).

// RUN: %clang -### -c --target=m68k-cdi %s 2>&1 | FileCheck %s
// CHECK: "-cc1" "-triple" "m68k-unknown-cdi"
// CHECK-SAME: "-mrelocation-model" "static"
// CHECK-SAME: "-internal-isystem" "{{[^"]*}}/include"
// CHECK-SAME: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}..{{/|\\\\}}m68k-cdi{{(/|\\\\)}}include"
// CHECK-NOT: "/usr/include"

// The os9 triple has its own sysroot.
// RUN: %clang -### -c --target=m68k-os9 %s 2>&1 | FileCheck %s --check-prefix=OS9
// OS9: "-cc1" "-triple" "m68k-unknown-os9"
// OS9: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}..{{/|\\\\}}m68k-os9{{(/|\\\\)}}include"

// Linking runs ld.lld to an ELF file that keeps its relocations, with the
// startup code first, then llvm-elf2os9 to write the program module.
// RUN: %clang -### --target=m68k-cdi --sysroot=%S/no-such %s -o hello \
// RUN:   -resource-dir=%S/Inputs/resource_dir 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LINK
// LINK: "{{[^"]*}}ld.lld{{(.exe)?}}" "-m" "m68kelf" "-static" "--emit-relocs"
// LINK-SAME: "--gc-sections" "-e" "_start"
// LINK-NOT: "-T"
// LINK-SAME: "-o" "[[ELF:[^"]*\.elf]]" "{{[^"]*}}crt0.o"
// LINK-SAME: "--start-group" "-lc" "--end-group"
// LINK-NEXT: "{{[^"]*}}llvm-elf2os9{{(.exe)?}}" "[[ELF]]" "-o" "hello"

// With the sysroot of the clang-retro package: os9.ld, libcdi.a and the
// builtins.
// RUN: %clang -### --target=m68k-cdi --sysroot=%S/Inputs/cdi_tree \
// RUN:   -resource-dir=%S/Inputs/resource_dir %s -o hello 2>&1 \
// RUN:   | FileCheck %s --check-prefix=TREE
// TREE: "-T" "{{[^"]*}}cdi_tree{{/|\\\\}}lib{{/|\\\\}}os9.ld"
// TREE-SAME: "{{[^"]*}}cdi_tree{{/|\\\\}}lib{{/|\\\\}}crt0.o"
// TREE-SAME: "--start-group" "-lc" "-lcdi"
// TREE-SAME: "{{[^"]*}}cdi_tree{{/|\\\\}}lib{{/|\\\\}}libclang_rt.builtins.a"
// TREE-SAME: "--end-group"

// -r stops at a relocatable ELF file.
// RUN: %clang -### --target=m68k-cdi --sysroot=%S/no-such -r %s \
// RUN:   -o part.o 2>&1 | FileCheck %s --check-prefix=RELOC
// RELOC: "{{[^"]*}}ld.lld{{(.exe)?}}" "-m" "m68kelf" "-r"
// RELOC-NOT: llvm-elf2os9
