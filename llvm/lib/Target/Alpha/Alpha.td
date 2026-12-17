//===-- Alpha.td - Describe the Alpha target ---------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The top-level description of the DEC Alpha target, for Windows NT on
// Alpha.
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

//===----------------------------------------------------------------------===//
// Subtarget features
//===----------------------------------------------------------------------===//

def FeatureBWX : SubtargetFeature<"bwx", "HasBWX", "true",
                                  "Byte and word loads and stores (BWX)">;
def FeatureCIX : SubtargetFeature<"cix", "HasCIX", "true",
                                  "Count instructions (CIX)">;
def FeatureFIX : SubtargetFeature<"fix", "HasFIX", "true",
                                  "Square root and register moves (FIX)">;
def FeatureMAX : SubtargetFeature<"max", "HasMAX", "true",
                                  "Multimedia instructions (MAX)">;

def HasBWX : Predicate<"Subtarget->hasBWX()">,
             AssemblerPredicate<(all_of FeatureBWX), "bwx">;
def HasCIX : Predicate<"Subtarget->hasCIX()">,
             AssemblerPredicate<(all_of FeatureCIX), "cix">;
def HasFIX : Predicate<"Subtarget->hasFIX()">,
             AssemblerPredicate<(all_of FeatureFIX), "fix">;
def HasMAX : Predicate<"Subtarget->hasMAX()">,
             AssemblerPredicate<(all_of FeatureMAX), "max">;

//===----------------------------------------------------------------------===//
// Registers and instructions
//===----------------------------------------------------------------------===//

include "AlphaRegisterInfo.td"
include "AlphaInstrInfo.td"
include "AlphaPatterns.td"
include "AlphaCallingConv.td"

def AlphaInstrInfo : InstrInfo;

defm : RemapAllTargetPseudoPointerOperands<GPRC>;

//===----------------------------------------------------------------------===//
// Processors
//===----------------------------------------------------------------------===//

// The 21064 (EV4) is the CPU of the first Windows NT systems. It is the
// default.
def : ProcessorModel<"generic", NoSchedModel, []>;
def : ProcessorModel<"ev4", NoSchedModel, []>;
def : ProcessorModel<"ev45", NoSchedModel, []>;
def : ProcessorModel<"ev5", NoSchedModel, []>;
def : ProcessorModel<"ev56", NoSchedModel, [FeatureBWX]>;
def : ProcessorModel<"pca56", NoSchedModel, [FeatureBWX, FeatureMAX]>;
def : ProcessorModel<"ev6", NoSchedModel, [FeatureBWX, FeatureFIX, FeatureMAX]>;
def : ProcessorModel<"ev67", NoSchedModel,
                     [FeatureBWX, FeatureCIX, FeatureFIX, FeatureMAX]>;

//===----------------------------------------------------------------------===//
// Assembler
//===----------------------------------------------------------------------===//

def AlphaAsmParser : AsmParser {
  let ShouldEmitMatchRegisterAltName = 0;
}

def AlphaAsmParserVariant : AsmParserVariant {
  let RegisterPrefix = "";
}

def Alpha : Target {
  let InstructionSet = AlphaInstrInfo;
  let AssemblyParsers = [AlphaAsmParser];
  let AssemblyParserVariants = [AlphaAsmParserVariant];
  let AllowRegisterRenaming = 1;
}
