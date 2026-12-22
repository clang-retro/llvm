//===-- SuperHAsmPrinter.cpp - SuperH assembly printer --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file prints the SuperH machine code as assembly or as an object. The
// constant pool entries are in the code (see SuperHConstantIslandPass.cpp),
// so the printer does not make a separate constant pool section.
//
//===----------------------------------------------------------------------===//

#include "MCTargetDesc/SuperHBaseInfo.h"
#include "MCTargetDesc/SuperHInstPrinter.h"
#include "SuperH.h"
#include "SuperHConstantPoolValue.h"
#include "SuperHInstrInfo.h"
#include "SuperHMCInstLower.h"
#include "SuperHTargetMachine.h"
#include "TargetInfo/SuperHTargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineConstantPool.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/IR/DataLayout.h"
#include "llvm/MC/MCAsmInfo.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

#define DEBUG_TYPE "superh-asm-printer"

namespace {

class SuperHAsmPrinter : public AsmPrinter {
public:
  static char ID;

  explicit SuperHAsmPrinter(TargetMachine &TM,
                            std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "SuperH Assembly Printer"; }

  /// Print an instruction, or each instruction of a bundle (a branch and
  /// its delay slot).
  void emitInstruction(const MachineInstr *MI) override;

  /// The constant pool entries are in the code.
  void emitConstantPool() override {
    // SHmedia code has no constant islands: the generic printer writes
    // the constant pool.
    if (MF->getSubtarget<SuperHSubtarget>().inSHmedia())
      AsmPrinter::emitConstantPool();
  }

  /// Emit the address that a SuperH constant pool entry holds.
  void emitMachineConstantPoolValue(MachineConstantPoolValue *MCPV) override;

  /// Print an operand of inline assembly.
  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &OS) override;
  /// Print a memory operand of inline assembly: @rn.
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &OS) override;

private:
  /// Emit one constant pool entry with its label.
  void emitConstPoolEntry(const MachineInstr &MI);

  /// Write the instructions of an SHmedia branch, call or return pseudo
  /// instruction. Return false for the other instructions.
  bool emitSHmediaPseudo(const MachineInstr &MI);
};

} // namespace

char SuperHAsmPrinter::ID = 0;

INITIALIZE_PASS(SuperHAsmPrinter, "superh-asm-printer",
                "SuperH Assembly Printer", false, false)

/// Emit the address that a SuperH constant pool entry holds.
void SuperHAsmPrinter::emitMachineConstantPoolValue(
    MachineConstantPoolValue *MCPV) {
  auto *V = static_cast<SuperHConstantPoolValue *>(MCPV);
  const MCSymbol *Sym = nullptr;
  switch (V->getKind()) {
  case SuperHConstantPoolValue::Symbol:
    Sym = GetExternalSymbolSymbol(V->getSymbol());
    break;
  case SuperHConstantPoolValue::JumpTable:
    Sym = GetJTISymbol(V->getJumpTableIndex());
    break;
  case SuperHConstantPoolValue::Block:
    Sym = V->getBlock()->getSymbol();
    break;
  }
  OutStreamer->emitValue(MCSymbolRefExpr::create(Sym, OutContext), 4);
}

/// Emit one constant pool entry: the label, then the value.
void SuperHAsmPrinter::emitConstPoolEntry(const MachineInstr &MI) {
  unsigned LabelId = MI.getOperand(0).getImm();
  unsigned CPI = MI.getOperand(1).getIndex();
  const MachineConstantPoolEntry &MCPE =
      MF->getConstantPool()->getConstants()[CPI];
  // The size operand includes the padding before a 4-byte entry that
  // follows the 2-byte entries.
  if (MI.getOperand(2).getImm() >
      int64_t(MCPE.getSizeInBytes(MF->getDataLayout())))
    emitAlignment(Align(4));
  OutStreamer->emitLabel(GetCPISymbol(LabelId));
  if (MCPE.isMachineConstantPoolEntry())
    emitMachineConstantPoolValue(MCPE.Val.MachineCPVal);
  else
    emitGlobalConstant(MF->getDataLayout(), MCPE.Val.ConstVal);
}

/// Return the opcode of the SHmedia branch with condition CC.
static unsigned getSMBranchOpcode(int64_t CC, bool Imm) {
  using namespace SHmedia;
  if (Imm)
    return CC == CondEQ ? SH::SM_BEQI : SH::SM_BNEI;
  switch (CC) {
  case CondEQ:
    return SH::SM_BEQ;
  case CondNE:
    return SH::SM_BNE;
  case CondGT:
    return SH::SM_BGT;
  case CondGE:
    return SH::SM_BGE;
  case CondGTU:
    return SH::SM_BGTU;
  case CondGEU:
    return SH::SM_BGEU;
  default:
    llvm_unreachable("unexpected SHmedia condition");
  }
}

/// Write an SHmedia branch, call or return. Each one loads tr0 with "pt"
/// (a label or a symbol) or "ptabs" (a register), then branches through
/// tr0: blink (r18 gets the return address of a call; r63 discards it) or
/// a conditional branch.
bool SuperHAsmPrinter::emitSHmediaPseudo(const MachineInstr &MI) {
  SuperHMCInstLower Lower(OutContext, *this);
  auto Emit = [&](unsigned Opc, ArrayRef<MCOperand> Ops) {
    MCInst I;
    I.setOpcode(Opc);
    for (const MCOperand &Op : Ops)
      I.addOperand(Op);
    EmitToStreamer(*OutStreamer, I);
  };
  auto Reg = [](MCRegister R) { return MCOperand::createReg(R); };
  auto Lowered = [&](const MachineOperand &MO) {
    MCOperand Op;
    Lower.lowerOperand(MO, Op);
    return Op;
  };
  const MCOperand TR0 = Reg(SH::TR0);

  switch (MI.getOpcode()) {
  case SH::SM_BR:
    Emit(SH::SM_PT, {TR0, Lowered(MI.getOperand(0))});
    Emit(SH::SM_BLINK, {Reg(SH::R63), TR0});
    return true;
  case SH::SM_BCC:
  case SH::SM_BCCI:
    Emit(SH::SM_PT, {TR0, Lowered(MI.getOperand(3))});
    Emit(getSMBranchOpcode(MI.getOperand(0).getImm(),
                           MI.getOpcode() == SH::SM_BCCI),
         {Lowered(MI.getOperand(1)), Lowered(MI.getOperand(2)), TR0});
    return true;
  case SH::SM_BRIND:
    Emit(SH::SM_PTABS, {TR0, Lowered(MI.getOperand(0))});
    Emit(SH::SM_BLINK, {Reg(SH::R63), TR0});
    return true;
  case SH::SM_CALL:
    Emit(SH::SM_PT, {TR0, Lowered(MI.getOperand(0))});
    Emit(SH::SM_BLINK, {Reg(SH::R18), TR0});
    return true;
  case SH::SM_CALLR:
    Emit(SH::SM_PTABS, {TR0, Lowered(MI.getOperand(0))});
    Emit(SH::SM_BLINK, {Reg(SH::R18), TR0});
    return true;
  case SH::SM_RET:
    Emit(SH::SM_PTABS, {TR0, Reg(SH::R18)});
    Emit(SH::SM_BLINK, {Reg(SH::R63), TR0});
    return true;
  default:
    return false;
  }
}

/// Print an instruction, or each instruction of a bundle.
void SuperHAsmPrinter::emitInstruction(const MachineInstr *MI) {
  if (MI->getOpcode() == SH::CONSTPOOL_ENTRY) {
    emitConstPoolEntry(*MI);
    return;
  }
  if (emitSHmediaPseudo(*MI))
    return;
  SuperHMCInstLower Lower(OutContext, *this);
  MachineBasicBlock::const_instr_iterator I = MI->getIterator();
  MachineBasicBlock::const_instr_iterator E = MI->getParent()->instr_end();
  do {
    if (I->isBundle())
      continue;
    MCInst TmpInst;
    Lower.lower(*I, TmpInst);
    EmitToStreamer(*OutStreamer, TmpInst);
  } while (++I != E && I->isInsideBundle());
}

/// Print an operand of inline assembly.
bool SuperHAsmPrinter::PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                                       const char *ExtraCode, raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, OS);
  const MachineOperand &MO = MI->getOperand(OpNo);
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    OS << SuperHInstPrinter::getRegisterName(MO.getReg());
    return false;
  case MachineOperand::MO_Immediate:
    OS << MO.getImm();
    return false;
  default:
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, OS);
  }
}

/// Print a memory operand of inline assembly: @rn.
bool SuperHAsmPrinter::PrintAsmMemoryOperand(const MachineInstr *MI,
                                             unsigned OpNo,
                                             const char *ExtraCode,
                                             raw_ostream &OS) {
  if (ExtraCode && ExtraCode[0])
    return true;
  const MachineOperand &MO = MI->getOperand(OpNo);
  if (!MO.isReg())
    return true;
  OS << '@' << SuperHInstPrinter::getRegisterName(MO.getReg());
  return false;
}

/// Register the assembly printers.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeSuperHAsmPrinter() {
  RegisterAsmPrinter<SuperHAsmPrinter> X(getTheSuperHTarget());
  RegisterAsmPrinter<SuperHAsmPrinter> Y(getTheSuperHLETarget());
}
