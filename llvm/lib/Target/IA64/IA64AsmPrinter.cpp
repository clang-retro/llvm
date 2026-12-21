//===-- IA64AsmPrinter.cpp - Print out IA64 LLVM as assembly --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains a printer that converts the machine-dependent LLVM code
// to GNU 'gas'-compatible IA-64 assembly.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64MCInstLower.h"
#include "MCTargetDesc/IA64InstPrinter.h"
#include "MCTargetDesc/IA64MCAsmInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "MCTargetDesc/IA64TargetStreamer.h"
#include "TargetInfo/IA64TargetInfo.h"
#include "llvm/CodeGen/AsmPrinter.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/IR/EHPersonalities.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/GlobalAlias.h"
#include "llvm/MC/MCExpr.h"
#include "llvm/MC/MCInst.h"
#include "llvm/MC/MCStreamer.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"

using namespace llvm;

#define DEBUG_TYPE "asm-printer"

namespace {
class IA64AsmPrinter : public AsmPrinter {
  // Per-function state for driving the IA-64 unwind directives (see
  // emitInstruction). Reset in emitFunctionBodyStart.
  bool EmittedBody = false;
  bool EmittedFFrame = false;
  // A framed function with code after an epilogue needs .label_state /
  // .copy_state: each block after a return block starts a new body region
  // with the state of the frame (see emitBasicBlockStart).
  bool NeedCopyState = false;
  // Set while lowering a GlobalAlias's aliasee: an alias names the aliasee's
  // entry-point symbol directly (`A = B`), so suppress the @fptr descriptor
  // wrapping lowerConstant applies to functions stored in data. See
  // emitGlobalAlias / lowerConstant.
  bool InAliasLowering = false;

  IA64TargetStreamer &getTargetStreamer() {
    return static_cast<IA64TargetStreamer &>(*OutStreamer->getTargetStreamer());
  }

public:
  static char ID;

  explicit IA64AsmPrinter(TargetMachine &TM,
                          std::unique_ptr<MCStreamer> Streamer)
      : AsmPrinter(TM, std::move(Streamer), ID) {}

  StringRef getPassName() const override { return "IA64 Assembly Printer"; }

  void emitStartOfAsmFile(Module &M) override;
  void emitFunctionEntryLabel() override;
  void emitFunctionBodyStart() override;
  void emitFunctionBodyEnd() override;
  void emitBasicBlockStart(const MachineBasicBlock &MBB) override;
  void emitInstruction(const MachineInstr *MI) override;
  bool PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                       const char *ExtraCode, raw_ostream &O) override;
  bool PrintAsmMemoryOperand(const MachineInstr *MI, unsigned OpNo,
                             const char *ExtraCode, raw_ostream &O) override;
  void emitGlobalAlias(const Module &M, const GlobalAlias &GA) override;
  const MCExpr *lowerConstant(const Constant *CV, const Constant *BaseCV,
                              uint64_t Offset) override;
};
} // end anonymous namespace

char IA64AsmPrinter::ID = 0;

void IA64AsmPrinter::emitStartOfAsmFile(Module & /*M*/) {
  // The IA-64 assembly preamble expected by GNU gas, matching the pre-removal
  // output. (lsb should be msb on HP-UX; we only support 64-bit.) The object
  // streamer needs none of it: IA64TargetELFStreamer sets the ELF flags.
  if (!OutStreamer->hasRawTextSupport())
    return;
  OutStreamer->emitRawText(StringRef("\t.psr\tlsb"));
  OutStreamer->emitRawText(StringRef("\t.radix\tC"));
  OutStreamer->emitRawText(StringRef("\t.psr\tabi64"));
}

void IA64AsmPrinter::emitFunctionEntryLabel() {
  // Open the unwind region before the function label, the way gcc does. The
  // prologue/body directives are emitted per-instruction in emitInstruction;
  // .endp follows the body in emitFunctionBodyEnd.
  getTargetStreamer().emitProc(CurrentFnSym);
  AsmPrinter::emitFunctionEntryLabel();
}

/// Return true if the last instruction of \p MBB (stops and meta
/// instructions left out) is a return.
static bool endsWithReturn(const MachineBasicBlock &MBB) {
  for (const MachineInstr &MI : llvm::reverse(MBB)) {
    if (MI.isMetaInstruction() || MI.getOpcode() == IA64::STOP)
      continue;
    return MI.isReturn();
  }
  return false;
}

void IA64AsmPrinter::emitFunctionBodyStart() {
  EmittedBody = false;
  EmittedFFrame = false;

  // A '.restore sp' tells the unwinder that the frame is gone from there to
  // the end of its region. A framed function with code after a return block
  // (another return block, or landing pads and cold blocks) must start a new
  // region after each return block, with the state of the frame (.body and
  // .copy_state, see emitBasicBlockStart). A function whose only return
  // block is the last block emits a bare '.restore', as gcc does.
  // getStackSize() != 0 is exactly the has-a-frame (and therefore
  // has-a-'.restore sp') condition.
  NeedCopyState = false;
  if (MF->getFrameInfo().getStackSize() != 0)
    for (const MachineBasicBlock &MBB : *MF)
      if (endsWithReturn(MBB) && &MBB != &MF->back()) {
        NeedCopyState = true;
        break;
      }
}

void IA64AsmPrinter::emitBasicBlockStart(const MachineBasicBlock &MBB) {
  AsmPrinter::emitBasicBlockStart(MBB);
  // The block after a return block has the frame again: start a new body
  // region with the state that .label_state 1 kept after the prologue.
  if (NeedCopyState && EmittedBody && MBB.getIterator() != MF->begin() &&
      endsWithReturn(*std::prev(MBB.getIterator()))) {
    IA64TargetStreamer &TS = getTargetStreamer();
    TS.emitBody();
    TS.emitCopyState(1);
  }
}

void IA64AsmPrinter::emitFunctionBodyEnd() {
  // With the IA-64 exception tables, IA64Exception ends a procedure that has
  // a personality routine after the routine and the language-specific data.
  // The code ends here, so that the end label of the function (for the debug
  // information) gets its address before that.
  if (getModuleExceptionModel() == ExceptionHandling::IA64 &&
      needsPersonalityInUnwindInfo(MF->getFunction(),
                                   !MF->getLandingPads().empty()))
    getTargetStreamer().emitCodeEnd();
  else
    getTargetStreamer().emitEndP(CurrentFnSym);
}

/// Get the offset from the stack pointer of the end of the prologue of the
/// slot that frame-setup store \p MI writes, from the instructions before
/// it: "adds r22 = off, rB" or "movl r22 = off ;; add r22 = rB, r22", with rB
/// the stack pointer (r12) or the frame pointer (r5), which holds the same
/// value at that point. Return false if the address is not of this form.
static bool getSpillOffset(const MachineInstr &MI, int64_t &Off) {
  Register Addr = MI.getOperand(0).getReg();
  const MachineBasicBlock &MBB = *MI.getParent();
  auto It = MI.getIterator();
  // Skip the stops between the address and the store.
  auto Prev = [&]() -> const MachineInstr * {
    while (It != MBB.begin()) {
      --It;
      if (It->getOpcode() != IA64::STOP && !It->isMetaInstruction())
        return &*It;
    }
    return nullptr;
  };
  auto IsBase = [](Register R) { return R == IA64::r12 || R == IA64::r5; };
  const MachineInstr *A = Prev();
  if (!A || A->getOperand(0).getReg() != Addr)
    return false;
  if (A->getOpcode() == IA64::ADDIMM22 && IsBase(A->getOperand(1).getReg()) &&
      A->getOperand(2).isImm()) {
    Off = A->getOperand(2).getImm();
    return true;
  }
  if (A->getOpcode() == IA64::ADD && IsBase(A->getOperand(1).getReg()) &&
      A->getOperand(2).getReg() == Addr) {
    const MachineInstr *M = Prev();
    if (M && M->getOpcode() == IA64::MOVLIMM64 &&
        M->getOperand(0).getReg() == Addr && M->getOperand(1).isImm()) {
      Off = M->getOperand(1).getImm();
      return true;
    }
  }
  return false;
}

void IA64AsmPrinter::emitInstruction(const MachineInstr *MI) {
  IA64TargetStreamer &TS = getTargetStreamer();

  // Emit the IA-64 unwind directive that describes this prologue/epilogue
  // instruction, before the instruction itself, so gas associates the unwind
  // record with the right PC. The prologue (alloc, the rp save, the stack
  // adjust) is tagged FrameSetup by frame lowering and ISel; the stack restore
  // is tagged FrameDestroy. The first non-prologue instruction ends the
  // prologue region with .body.
  if (MI->getFlag(MachineInstr::FrameSetup)) {
    switch (MI->getOpcode()) {
    case IA64::ALLOC:
      // alloc copies the caller's ar.pfs into its destination register.
      TS.emitPrologueDirective();
      TS.emitSaveARPFS(IA64InstPrinter::getRegisterName(
          MI->getOperand(0).getReg().asMCReg()));
      break;
    case IA64::MOV: {
      // The return-pointer save is 'mov rN = rp'. A frame of variable size
      // keeps the previous stack pointer in a stacked register: 'mov rN = r12'
      // before the stack-pointer adjustment (.vframe). The frame-pointer setup
      // 'mov r5 = r12' comes after the adjustment.
      Register Dst = MI->getOperand(0).getReg();
      Register Src = MI->getOperand(1).getReg();
      if (Src == IA64::rp)
        TS.emitSaveRP(IA64InstPrinter::getRegisterName(Dst.asMCReg()));
      else if (Src == IA64::r12 && Dst != IA64::r5 && !EmittedFFrame) {
        TS.emitVFrame(IA64InstPrinter::getRegisterName(Dst.asMCReg()));
        EmittedFFrame = true;
      }
      break;
    }
    case IA64::ADDIMM22:
    case IA64::ADD:
      // The stack-pointer adjustment writes r12; the .fframe value is the final
      // frame size frame lowering settled on. A frame of variable size gave
      // .vframe before it.
      if (!EmittedFFrame && MI->getOperand(0).getReg() == IA64::r12) {
        TS.emitFFrame(MF->getFrameInfo().getStackSize());
        EmittedFFrame = true;
      }
      break;
    case IA64::ST8: {
      // The prologue saves the frame pointer (r5) and the other preserved
      // registers that the function uses (r4, r6, r7) to the memory stack.
      // The unwinder restores them from psp - offset: psp is the stack pointer
      // after the prologue plus the frame size.
      Register Src = MI->getOperand(1).getReg();
      int64_t Off;
      bool Preserved = Src == IA64::r4 || Src == IA64::r5 || Src == IA64::r6 ||
                       Src == IA64::r7;
      if (Preserved && getSpillOffset(*MI, Off))
        TS.emitSpill(IA64InstPrinter::getRegisterName(Src.asMCReg()),
                     int64_t(MF->getFrameInfo().getStackSize()) - Off,
                     /*PSPRel=*/true);
      break;
    }
    }
  } else if (!EmittedBody && !MI->isMetaInstruction() &&
             MI->getOpcode() != IA64::STOP) {
    // End the prologue region at the first real body instruction. Skip the
    // bundler's STOP (';;') pseudo: one can land between prologue instructions
    // (e.g. the forced stop after 'alloc'), and treating it as the body start
    // would push .fframe / a late .save past .body.
    TS.emitBody();
    EmittedBody = true;
    if (NeedCopyState)
      TS.emitLabelState(1);
  }

  if (MI->getFlag(MachineInstr::FrameDestroy) &&
      (MI->getOpcode() == IA64::ADDIMM22 || MI->getOpcode() == IA64::ADD) &&
      MI->getOperand(0).getReg() == IA64::r12) {
    TS.emitRestoreSP();
  }

  IA64MCInstLower Lower(OutContext, *this);
  MCInst TmpInst;
  Lower.Lower(MI, TmpInst);
  EmitToStreamer(*OutStreamer, TmpInst);
}

// Print an inline-asm operand referenced by a '$N' substitution. We handle the
// no-modifier register and immediate cases (covering the 'r'/'f' and immediate
// constraints); anything else defers to the generic AsmPrinter handler.
/// Return the name of register \p Reg for the inline assembly of \p MI.
/// The integrated assembler parses each inline assembly statement alone: it
/// does not see the alloc of the function, so it cannot know which register
/// out0-out7 name. Give these as rN, from the alloc of the function.
static std::string inlineAsmRegName(const MachineInstr *MI, MCRegister Reg) {
  if (Reg >= IA64::out0 && Reg <= IA64::out7) {
    for (const MachineBasicBlock &MBB : *MI->getMF())
      for (const MachineInstr &A : MBB)
        if (A.getOpcode() == IA64::ALLOC)
          return "r" +
                 std::to_string(32 + A.getOperand(1).getImm() +
                                A.getOperand(2).getImm() + (Reg - IA64::out0));
  }
  return IA64InstPrinter::getRegisterName(Reg);
}

bool IA64AsmPrinter::PrintAsmOperand(const MachineInstr *MI, unsigned OpNo,
                                     const char *ExtraCode, raw_ostream &O) {
  if (ExtraCode && ExtraCode[0])
    // We define no IA-64-specific modifiers; let the generic handler try.
    return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, O);

  const MachineOperand &MO = MI->getOperand(OpNo);
  switch (MO.getType()) {
  case MachineOperand::MO_Register:
    O << inlineAsmRegName(MI, MO.getReg().asMCReg());
    return false;
  case MachineOperand::MO_Immediate:
    O << MO.getImm();
    return false;
  default:
    break;
  }
  return AsmPrinter::PrintAsmOperand(MI, OpNo, ExtraCode, O);
}

// An inline-asm memory operand ('m'): the address lives in a single register,
// dereferenced as '[rN]'.
bool IA64AsmPrinter::PrintAsmMemoryOperand(const MachineInstr *MI,
                                           unsigned OpNo, const char *ExtraCode,
                                           raw_ostream &O) {
  if (ExtraCode && ExtraCode[0])
    return AsmPrinter::PrintAsmMemoryOperand(MI, OpNo, ExtraCode, O);

  const MachineOperand &MO = MI->getOperand(OpNo);
  if (!MO.isReg())
    return true;
  O << '[' << inlineAsmRegName(MI, MO.getReg().asMCReg()) << ']';
  return false;
}

// A GlobalAlias is just another name for the aliasee's symbol; on IA-64 a
// function alias must resolve to the aliasee's *entry point*, not its function
// descriptor. The generic AsmPrinter lowers the aliasee through lowerConstant()
// (which wraps functions in @fptr), so `A = @fptr(B)` would be emitted: that
// both mis-aliases A to the descriptor and makes GNU as abort (a symbol's value
// expression can't be an @fptr pseudo-fixup - "Case value 64 unexpected" in
// resolve_symbol_value). Flag the alias context so lowerConstant emits the bare
// entry-point symbol, yielding the correct `A = B`.
void IA64AsmPrinter::emitGlobalAlias(const Module &M, const GlobalAlias &GA) {
  InAliasLowering = true;
  AsmPrinter::emitGlobalAlias(M, GA);
  InAliasLowering = false;
}

const MCExpr *IA64AsmPrinter::lowerConstant(const Constant *CV,
                                            const Constant *BaseCV,
                                            uint64_t Offset) {
  // A function pointer stored in data is the address of the function's
  // descriptor { entry, gp }, not its entry point: emit data8 @fptr(f). The
  // linker materializes the .opd descriptor; an indirect call dereferences it.
  // (Skipped under alias lowering, where the alias must equal the entry point.)
  if (const auto *F = dyn_cast<Function>(CV)) {
    const MCExpr *E = MCSymbolRefExpr::create(getSymbol(F), OutContext);
    if (InAliasLowering)
      return E;
    return MCSpecifierExpr::create(E, IA64::S_FPTR, OutContext);
  }
  return AsmPrinter::lowerConstant(CV, BaseCV, Offset);
}

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void
LLVMInitializeIA64AsmPrinter() {
  RegisterAsmPrinter<IA64AsmPrinter> X(getTheIA64Target());
}
