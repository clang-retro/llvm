//===-- Z80.td - Describe the Z80 and 8080 target ----------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Z80 backend covers the Intel 8080, the Zilog Z80 and the Sharp SM83
// (the CPU of the Game Boy). The 8080's instruction set is the base. The
// Z80 adds IX and IY, the CB, ED, DD and FD groups, and relative jumps. The
// SM83 has the relative jumps and the CB group of the Z80, but not the other
// Z80 additions; it does not have some 8080 instructions (EX DE,HL,
// EX (SP),HL, LD HL,(nn), LD (nn),HL, IN, OUT and the parity and sign
// conditions), and it adds its own (LDH, LD A,(HL+), ADD SP,e, SWAP).
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

def FeatureJR : SubtargetFeature<"jr", "HasJR", "true",
                                 "Relative jumps (JR)">;
def FeatureCB : SubtargetFeature<"cb", "HasCB", "true",
                                 "The CB group: bit operations and shifts">;
def FeatureZ80 : SubtargetFeature<"z80", "HasZ80", "true",
                                  "Zilog Z80 instructions",
                                  [FeatureJR, FeatureCB]>;
def FeatureSM83 : SubtargetFeature<"sm83", "HasSM83", "true",
                                   "Sharp SM83 (Game Boy) instructions",
                                   [FeatureJR, FeatureCB]>;

def : ProcessorModel<"i8080", NoSchedModel, []>;
def : ProcessorModel<"i8085", NoSchedModel, []>;
def : ProcessorModel<"z80", NoSchedModel, [FeatureZ80]>;
def : ProcessorModel<"sm83", NoSchedModel, [FeatureSM83]>;
def : ProcessorModel<"gbz80", NoSchedModel, [FeatureSM83]>;

include "Z80RegisterInfo.td"
include "Z80InstrInfo.td"

defm : RemapAllTargetPseudoPointerOperands<GR16>;

// BC survives a call (and IX, which is reserved for the frame).
def CSR_Z80 : CalleeSavedRegs<(add BC)>;

def Z80InstrInfo : InstrInfo;

def Z80AsmParser : AsmParser {
  let ShouldEmitMatchRegisterName = 0;
}

def Z80AsmParserVariant : AsmParserVariant {
  // "(hl)", "(ix+5)" and "(1234h)" are separate tokens.
  let TokenizingCharacters = "()";
}

def Z80AsmWriter : AsmWriter {
  int PassSubtarget = 0;
}

def Z80 : Target {
  let InstructionSet = Z80InstrInfo;
  let AssemblyParsers = [Z80AsmParser];
  let AssemblyParserVariants = [Z80AsmParserVariant];
  let AssemblyWriters = [Z80AsmWriter];
  let AllowRegisterRenaming = 1;
}
