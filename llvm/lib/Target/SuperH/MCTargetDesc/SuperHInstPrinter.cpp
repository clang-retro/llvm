//===-- SuperHInstPrinter.cpp - Print SuperH instructions -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHInstPrinter.h"
#include "SuperHBaseInfo.h"
#include "SuperHDSPCodec.h"
#include "SuperHMCTargetDesc.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCRegisterInfo.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

#define DEBUG_TYPE "asm-printer"

// The generated alias printer names the register classes with the target
// name.
namespace llvm {
namespace SuperH {
using namespace SH;
} // namespace SuperH
} // namespace llvm

#define PRINT_ALIAS_INSTR
#include "SuperHGenAsmWriter.inc"

void SuperHInstPrinter::printRegName(raw_ostream &OS, MCRegister Reg) {
  OS << getRegisterName(Reg);
}

void SuperHInstPrinter::printInst(const MCInst *MI, uint64_t Address,
                                  StringRef Annot, const MCSubtargetInfo &STI,
                                  raw_ostream &O) {
  // The SH-DSP double data transfer and parallel instruction: the code of
  // SuperHDSPCodec makes the text from the bits.
  unsigned Opc = MI->getOpcode();
  if (Opc == SH::DSP_DDT || Opc == SH::DSP_PPI) {
    std::string Text;
    bool SH4AL = STI.hasFeature(SuperH::FeatureSH4A);
    uint32_t Bits = uint32_t(MI->getOperand(0).getImm());
    bool Valid = Opc == SH::DSP_DDT ? SuperHDSP::printDDT(Bits, SH4AL, Text)
                                    : SuperHDSP::printPPI(Bits, SH4AL, Text);
    O << '\t' << (Valid ? Text : std::string("<invalid DSP instruction>"));
    printAnnotation(O, Annot);
    return;
  }
  if (!printAliasInstr(MI, Address, O))
    printInstruction(MI, Address, O);
  printAnnotation(O, Annot);
}

void SuperHInstPrinter::printOperand(const MCInst *MI, unsigned OpNo,
                                     raw_ostream &O) {
  const MCOperand &MO = MI->getOperand(OpNo);
  if (MO.isReg()) {
    printRegName(O, MO.getReg());
    return;
  }
  if (MO.isImm()) {
    O << MO.getImm();
    return;
  }
  MAI.printExpr(O, *MO.getExpr());
}

void SuperHInstPrinter::printPCRel(const MCInst *MI, uint64_t Address,
                                   unsigned OpNo, raw_ostream &O) {
  const MCOperand &MO = MI->getOperand(OpNo);
  if (!MO.isImm()) {
    printOperand(MI, OpNo, O);
    return;
  }
  int64_t Offset = MO.getImm();
  if (PrintBranchImmAsAddress) {
    O << formatHex(uint64_t(uint32_t(Address + Offset)));
    return;
  }
  O << '.';
  if (Offset >= 0)
    O << '+';
  O << Offset;
}

void SuperHInstPrinter::printSMCReg(const MCInst *MI, unsigned OpNo,
                                    raw_ostream &O) {
  unsigned N = unsigned(MI->getOperand(OpNo).getImm());
  StringRef Name = SHII::getSMCRegName(N);
  if (Name.empty())
    O << "cr" << N;
  else
    O << Name;
}

void SuperHInstPrinter::printSMFP(const MCInst *MI, unsigned OpNo,
                                  raw_ostream &O) {
  O << "fp" << MRI.getEncodingValue(MI->getOperand(OpNo).getReg());
}
