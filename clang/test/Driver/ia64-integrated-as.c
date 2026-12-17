// Clang uses the integrated assembler for IA-64 by default. It writes the
// object and its .IA_64.unwind sections itself.
// RUN: %clang --target=ia64-unknown-linux-gnu -### -c %s 2>&1 \
// RUN:   | FileCheck --check-prefix=IAS %s
// IAS: "-cc1" "-triple" "ia64-unknown-linux-gnu"{{.*}}"-emit-obj"
// IAS-NOT: {{[/\\]}}as{{(.exe)?}}"

// -fno-integrated-as uses GNU as in explicit-stop mode.
// RUN: %clang --target=ia64-unknown-linux-gnu -fno-integrated-as -### -c %s \
// RUN:   2>&1 | FileCheck --check-prefix=GAS %s
// GAS: "-cc1" "-triple" "ia64-unknown-linux-gnu"{{.*}}"-S"
// GAS: as{{(.exe)?}}" "-x"
