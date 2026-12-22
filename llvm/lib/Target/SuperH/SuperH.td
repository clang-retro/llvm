//===-- SuperH.td - Describe the SuperH target machine -----*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This is the top level file of the SuperH (SH-1 to SH-4A and SH-2A) target. It gives
// the subtarget features, the processors, and the parts of the target.
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

//===----------------------------------------------------------------------===//
// Subtarget features
//===----------------------------------------------------------------------===//

// The ISA levels. Each level includes the levels below it. The SH-2A is a
// branch of its own: it has the SH-2 instructions, the dynamic shifts of the
// SH-3, and instructions of its own. It does not have the SH-3 system
// instructions.
def FeatureSH2 : SubtargetFeature<"sh2", "HasSH2", "true",
    "SH-2 instructions (mul.l, dmuls.l, dt, bt/s, braf, mac.l)">;
def FeatureDynShift : SubtargetFeature<"dyn-shift", "HasDynShift", "true",
    "Dynamic shifts (shad, shld)">;
def FeaturePref : SubtargetFeature<"pref", "HasPref", "true",
    "Prefetch (pref)">;
def FeatureSH2A : SubtargetFeature<"sh2a", "HasSH2A", "true",
    "SH-2A instructions (32-bit moves, movi20, bit operations, divs, "
    "register banks)",
    [FeatureSH2, FeatureDynShift, FeaturePref]>;
def FeatureSH3 : SubtargetFeature<"sh3", "HasSH3", "true",
    "SH-3 instructions (shad, shld, pref, banked registers, ldtlb)",
    [FeatureSH2, FeatureDynShift, FeaturePref]>;
// The J-core J2 is an open SH-2 with the dynamic shifts of the SH-3 and the
// compare-and-swap instruction cas.l. It does not have pref.
def FeatureJ2 : SubtargetFeature<"j2", "HasJ2", "true",
    "J-core J2 instructions (shad, shld, cas.l)",
    [FeatureSH2, FeatureDynShift]>;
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
    "Double-precision FPU (SH-4, SH-2A): double precision and pair moves",
    [FeatureFPU]>;
def FeatureFSCA : SubtargetFeature<"fsca", "HasFSCA", "true",
    "Use fsca (sine and cosine) in code generation", [FeatureFPUDouble]>;
def FeatureFSRRA : SubtargetFeature<"fsrra", "HasFSRRA", "true",
    "Use fsrra (reciprocal square root) in code generation",
    [FeatureFPUDouble]>;

// The SH-DSP unit. It uses the opcodes of the FPU, so a CPU has either the
// DSP or the FPU. With the SH-4A, the DSP is the SH4AL-DSP, which adds
// instructions (movx.l, movy.l, the nopx and nopy forms with r0 to r3, ldrc,
// setdmx, setdmy, clrdmxy, conditional pabs and prnd, pswap).
def FeatureDSP : SubtargetFeature<"dsp", "HasDSP", "true",
    "SH-DSP instructions (movs, movx, movy, the parallel DSP operations, "
    "repeat)">;

// The SH-5. Its SHcompact mode runs the SH-4 instructions. Its SHmedia mode
// runs 32-bit instructions with 64 general registers. "shmedia" is the mode
// of the assembler and the disassembler: the .mode directive changes it.
def FeatureSH5 : SubtargetFeature<"sh5", "HasSH5", "true",
    "SH-5 (SHcompact and SHmedia)", [FeatureSH4]>;
def FeatureSHmedia : SubtargetFeature<"shmedia", "InSHmedia", "true",
    "Assemble and disassemble SHmedia instructions", [FeatureSH5]>;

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
def HasSH2A : Predicate<"Subtarget->hasSH2A()">,
              AssemblerPredicate<(all_of FeatureSH2A), "sh2a">;
def HasDynShift : Predicate<"Subtarget->hasDynShift()">,
                  AssemblerPredicate<(all_of FeatureDynShift), "dyn-shift">;
def HasPref : Predicate<"Subtarget->hasPref()">,
              AssemblerPredicate<(all_of FeaturePref), "pref">;
def HasJ2 : Predicate<"Subtarget->hasJ2()">,
            AssemblerPredicate<(all_of FeatureJ2), "j2">;
def HasSH3 : Predicate<"Subtarget->hasSH3()">,
             AssemblerPredicate<(all_of FeatureSH3), "sh3">;
def HasSH4 : Predicate<"Subtarget->hasSH4()">,
             AssemblerPredicate<(all_of FeatureSH4), "sh4">;
def HasSH4A : Predicate<"Subtarget->hasSH4A()">,
              AssemblerPredicate<(all_of FeatureSH4A), "sh4a">;
def HasFPU : Predicate<"Subtarget->hasFPU()">,
             AssemblerPredicate<(all_of FeatureFPU), "fpu">;
// fsqrt is on the SH-3E, the SH-4 and the SH-2A, but not on the SH-2E.
def HasFSQRT : Predicate<"Subtarget->hasFPU() && Subtarget->hasDynShift()">,
               AssemblerPredicate<(all_of FeatureFPU, FeatureDynShift),
                                  "fpu,dyn-shift">;
def HasFPUDouble : Predicate<"Subtarget->hasFPUDouble()">,
                   AssemblerPredicate<(all_of FeatureFPUDouble),
                                      "fpu-double">;
// The SH-4 FPU instructions that the SH-2A FPU does not have: fipr, ftrv,
// fsca, fsrra and frchg.
def HasSH4FPU : Predicate<"Subtarget->hasFPUDouble() && Subtarget->hasSH4()">,
                AssemblerPredicate<(all_of FeatureFPUDouble, FeatureSH4),
                                   "fpu-double,sh4">;
// The 32-bit fmov of the SH-2A FPU.
def HasSH2AFPU : Predicate<"Subtarget->hasFPU() && Subtarget->hasSH2A()">,
                 AssemblerPredicate<(all_of FeatureFPU, FeatureSH2A),
                                    "fpu,sh2a">;
def HasSH2AFPUDouble
    : Predicate<"Subtarget->hasFPUDouble() && Subtarget->hasSH2A()">,
      AssemblerPredicate<(all_of FeatureFPUDouble, FeatureSH2A),
                         "fpu-double,sh2a">;
def HasFPCHG : Predicate<"Subtarget->hasFPUDouble() && Subtarget->hasSH4A()">,
               AssemblerPredicate<(all_of FeatureFPUDouble, FeatureSH4A),
                                  "fpu-double,sh4a">;
def HasDSP : Predicate<"Subtarget->hasDSP()">,
             AssemblerPredicate<(all_of FeatureDSP), "dsp">;
def HasSH4ALDSP : Predicate<"Subtarget->hasDSP() && Subtarget->hasSH4A()">,
                  AssemblerPredicate<(all_of FeatureDSP, FeatureSH4A),
                                     "dsp,sh4a">;
def InSHmedia : Predicate<"Subtarget->inSHmedia()">,
                AssemblerPredicate<(all_of FeatureSHmedia), "shmedia">;
// Code generation for the SH-1 to SH-4 instructions (and SHcompact). The
// predicate is not an assembler predicate: the assembler selects the
// instructions of a mode with the parser variant.
def NotSHmedia : Predicate<"!Subtarget->inSHmedia()">;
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
def : SHProc<"sh2a", [FeatureSH2A, FeatureFPUDouble]>;
def : SHProc<"sh2a-nofpu", [FeatureSH2A]>;
def : SHProc<"sh3", [FeatureSH3]>;
def : SHProc<"j2", [FeatureJ2]>;
def : SHProc<"sh-dsp", [FeatureSH2, FeatureDSP]>;
def : SHProc<"sh3-dsp", [FeatureSH3, FeatureDSP]>;
def : SHProc<"sh4al-dsp", [FeatureSH4A, FeatureDSP]>;
def : SHProc<"sh3e", [FeatureSH3, FeatureFPU]>;
def : SHProc<"sh4", [FeatureSH4, FeatureFPUDouble]>;
def : SHProc<"sh4-nofpu", [FeatureSH4]>;
def : SHProc<"sh4a", [FeatureSH4A, FeatureFPUDouble, FeatureFSCA,
                      FeatureFSRRA]>;
def : SHProc<"sh4a-nofpu", [FeatureSH4A]>;
// The SH-5 ABI keeps FPSCR.PR at 0 at function boundaries (single
// precision), as GCC -m4-single does.
def : SHProc<"sh5", [FeatureSH5, FeatureFPUSingle]>;
def : SHProc<"sh5-nofpu", [FeatureSH5]>;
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

// The SH-5 SHmedia syntax ("add r1,r2,r3", "ld.l r4,8,r5"). The parser
// uses this variant in SHmedia mode, so that "nop" and "add" find the
// SHmedia instructions.
def SHmediaAsmParserVariant : AsmParserVariant {
  let Variant = 1;
  let Name = "shmedia";
  let TokenizingCharacters = "#()+-@";
}

def SuperHAsmWriter : AsmWriter {
  let AsmWriterClassName = "InstPrinter";
}

def SuperH : Target {
  let InstructionSet = SuperHInstrInfo;
  let AssemblyParsers = [SuperHAsmParser];
  let AssemblyParserVariants = [SuperHAsmParserVariant,
                                SHmediaAsmParserVariant];
  let AssemblyWriters = [SuperHAsmWriter];
  let AllowRegisterRenaming = 1;
}
