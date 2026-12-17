//===-- SuperH.td - Describe the SuperH target machine -----*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This is the top level file of the SuperH (SH-1 to SH-4A) target. It gives
// the subtarget features, the processors, and the parts of the target.
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

//===----------------------------------------------------------------------===//
// Subtarget features
//===----------------------------------------------------------------------===//

// The ISA levels. Each level includes the levels below it.
def FeatureSH2 : SubtargetFeature<"sh2", "HasSH2", "true",
    "SH-2 instructions (mul.l, dmuls.l, dt, bt/s, braf, mac.l)">;
def FeatureSH3 : SubtargetFeature<"sh3", "HasSH3", "true",
    "SH-3 instructions (shad, shld, pref, banked registers, ldtlb)",
    [FeatureSH2]>;
def FeatureSH4 : SubtargetFeature<"sh4", "HasSH4", "true",
    "SH-4 instructions (movca.l, ocbi, ocbp, ocbwb, sgr, dbr)",
    [FeatureSH3]>;
def FeatureSH4A : SubtargetFeature<"sh4a", "HasSH4A", "true",
    "SH-4A instructions (movli.l, movco.l, movua.l, synco, icbi, prefi)",
    [FeatureSH4]>;

// The floating-point unit.
def FeatureFPU : SubtargetFeature<"fpu", "HasFPU", "true",
    "Single-precision FPU (SH-2E, SH-3E)">;
def FeatureFPUDouble : SubtargetFeature<"fpu-double", "HasFPUDouble", "true",
    "SH-4 FPU: double precision, pair moves, fipr, ftrv",
    [FeatureFPU]>;
def FeatureFSCA : SubtargetFeature<"fsca", "HasFSCA", "true",
    "Use fsca (sine and cosine) in code generation", [FeatureFPUDouble]>;
def FeatureFSRRA : SubtargetFeature<"fsrra", "HasFSRRA", "true",
    "Use fsrra (reciprocal square root) in code generation",
    [FeatureFPUDouble]>;

// ABI modes of the SH-4 FPU. They agree with the GCC options of the same
// names.
def FeatureFPUSingle : SubtargetFeature<"fpu-single", "FPUSingleDefault",
    "true", "FPSCR.PR is 0 at function boundaries (GCC -m4-single)",
    [FeatureFPUDouble]>;
def FeatureFPUSingleOnly : SubtargetFeature<"fpu-single-only",
    "FPUSingleOnly", "true",
    "double is 32 bits and FPSCR.PR is always 0 (GCC -m4-single-only)",
    [FeatureFPU]>;

//===----------------------------------------------------------------------===//
// Predicates
//===----------------------------------------------------------------------===//

def HasSH2 : Predicate<"Subtarget->hasSH2()">,
             AssemblerPredicate<(all_of FeatureSH2), "sh2">;
def HasSH3 : Predicate<"Subtarget->hasSH3()">,
             AssemblerPredicate<(all_of FeatureSH3), "sh3">;
def HasSH4 : Predicate<"Subtarget->hasSH4()">,
             AssemblerPredicate<(all_of FeatureSH4), "sh4">;
def HasSH4A : Predicate<"Subtarget->hasSH4A()">,
              AssemblerPredicate<(all_of FeatureSH4A), "sh4a">;
def HasFPU : Predicate<"Subtarget->hasFPU()">,
             AssemblerPredicate<(all_of FeatureFPU), "fpu">;
def HasFSQRT : Predicate<"Subtarget->hasFPU() && Subtarget->hasSH3()">,
               AssemblerPredicate<(all_of FeatureFPU, FeatureSH3),
                                  "fpu,sh3">;
def HasFPUDouble : Predicate<"Subtarget->hasFPUDouble()">,
                   AssemblerPredicate<(all_of FeatureFPUDouble),
                                      "fpu-double">;
def HasFPCHG : Predicate<"Subtarget->hasFPUDouble() && Subtarget->hasSH4A()">,
               AssemblerPredicate<(all_of FeatureFPUDouble, FeatureSH4A),
                                  "fpu-double,sh4a">;
def UseFSCA : Predicate<"Subtarget->hasFSCA()">;
def UseFSRRA : Predicate<"Subtarget->hasFSRRA()">;

//===----------------------------------------------------------------------===//
// Registers, instructions, calling conventions and scheduling
//===----------------------------------------------------------------------===//

include "SuperHRegisterInfo.td"
include "SuperHSchedule.td"
include "SuperHInstrInfo.td"
include "SuperHCallingConv.td"

defm : RemapAllTargetPseudoPointerOperands<GPR>;

def SuperHInstrInfo : InstrInfo;

//===----------------------------------------------------------------------===//
// Processors
//===----------------------------------------------------------------------===//

class SHProc<string Name, list<SubtargetFeature> Features>
    : ProcessorModel<Name, SH4Model, Features>;

def : SHProc<"generic", []>;
def : SHProc<"sh1", []>;
def : SHProc<"sh2", [FeatureSH2]>;
def : SHProc<"sh2e", [FeatureSH2, FeatureFPU]>;
def : SHProc<"sh3", [FeatureSH3]>;
def : SHProc<"sh3e", [FeatureSH3, FeatureFPU]>;
def : SHProc<"sh4", [FeatureSH4, FeatureFPUDouble]>;
def : SHProc<"sh4-nofpu", [FeatureSH4]>;
def : SHProc<"sh4a", [FeatureSH4A, FeatureFPUDouble, FeatureFSCA,
                      FeatureFSRRA]>;
def : SHProc<"sh4a-nofpu", [FeatureSH4A]>;
// The SH7091 is the CPU of the Sega Dreamcast. It has fsca and fsrra.
def : SHProc<"sh7091", [FeatureSH4, FeatureFPUDouble, FeatureFSCA,
                        FeatureFSRRA]>;
def : SHProc<"sh7750", [FeatureSH4, FeatureFPUDouble]>;
def : SHProc<"sh7751", [FeatureSH4, FeatureFPUDouble]>;
def : SHProc<"sh7780", [FeatureSH4A, FeatureFPUDouble, FeatureFSCA,
                        FeatureFSRRA]>;

//===----------------------------------------------------------------------===//
// Assembly syntax
//===----------------------------------------------------------------------===//

def SuperHAsmParser : AsmParser {
  let ShouldEmitMatchRegisterName = 1;
}

// The GNU syntax. The characters below are tokens of their own in the
// assembly strings, so that "@(disp,rn)" and "@-rn" match token by token.
def SuperHAsmParserVariant : AsmParserVariant {
  let Name = "gnu";
  let TokenizingCharacters = "#()+-@";
}

def SuperHAsmWriter : AsmWriter {
  let AsmWriterClassName = "InstPrinter";
}

def SuperH : Target {
  let InstructionSet = SuperHInstrInfo;
  let AssemblyParsers = [SuperHAsmParser];
  let AssemblyParserVariants = [SuperHAsmParserVariant];
  let AssemblyWriters = [SuperHAsmWriter];
  let AllowRegisterRenaming = 1;
}
