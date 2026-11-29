// Driver defaults for IBM AIX PS/2 on 32-bit x86.

// RUN: %clang -### -c --target=i386-ibm-aixps2 %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CC
// CC: "-cc1" "-triple" "i386-ibm-aixps2"
// CC-SAME: "-mrelocation-model" "static"
// CC-SAME: "-target-cpu" "i386"
// CC-SAME: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}..{{/|\\\\}}i386-ibm-aixps2{{/|\\\\}}usr{{/|\\\\}}include"
// CC-NOT: "/usr/include"

// RUN: %clang -### -c --target=i486-ibm-aixps2 %s 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CC-486
// CC-486: "-target-cpu" "i486"

// Static programs: ld.lld with the sysroot's aixps2.ld, crt1.o, -lc and the
// builtins, into an ELF file, and then llvm-elf2coff to write the COFF
// program, with its symbols.
// RUN: %clang -### --target=i386-ibm-aixps2 --sysroot=%S/Inputs/aixps2_tree \
// RUN:   -resource-dir=%S/Inputs/resource_dir %s -o hello 2>&1 \
// RUN:   | FileCheck %s --check-prefix=LD
// LD: "{{[^"]*}}ld.lld{{(.exe)?}}" "-m" "elf_i386" "-static"
// LD-SAME: "--build-id=none" "-z" "norelro" "-z" "nognustack"
// LD-SAME: "-T" "{{[^"]*}}aixps2_tree{{/|\\\\}}usr{{/|\\\\}}lib{{/|\\\\}}aixps2.ld"
// LD-SAME: "-o" "[[ELF:[^"]*\.elf]]"
// LD-SAME: "{{[^"]*}}aixps2_tree{{/|\\\\}}usr{{/|\\\\}}lib{{/|\\\\}}crt1.o"
// LD-SAME: "-L{{[^"]*}}aixps2_tree{{/|\\\\}}usr{{/|\\\\}}lib"
// LD-SAME: "--start-group" "-lc"
// LD-SAME: "{{[^"]*}}aixps2_tree{{/|\\\\}}usr{{/|\\\\}}lib{{/|\\\\}}libclang_rt.builtins.a"
// LD-SAME: "--end-group"
// LD-NEXT: "{{[^"]*}}llvm-elf2coff{{(.exe)?}}" "[[ELF]]" "-o" "hello" "--magic=aixps2" "--symbols"

// -s leaves the symbols out; -r stops at the ELF file.
// RUN: %clang -### --target=i386-ibm-aixps2 --sysroot=%S/Inputs/aixps2_tree \
// RUN:   -s %s -o hello 2>&1 | FileCheck %s --check-prefix=STRIP
// STRIP: llvm-elf2coff{{(.exe)?}}" "{{[^"]*}}.elf" "-o" "hello" "--magic=aixps2"{{$}}
// RUN: %clang -### --target=i386-ibm-aixps2 --sysroot=%S/Inputs/aixps2_tree \
// RUN:   -r %s -o hello.o 2>&1 | FileCheck %s --check-prefix=RELOC
// RELOC: "-r"
// RELOC-NOT: llvm-elf2coff

// RUN: %clang -### --target=i386-ibm-aixps2 --sysroot=%S/Inputs/aixps2_tree \
// RUN:   -nostdlib %s -o hello 2>&1 | FileCheck %s --check-prefix=NOSTD
// NOSTD-NOT: crt1.o
// NOSTD-NOT: "-lc"
