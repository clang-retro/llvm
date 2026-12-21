//===-- IA64TargetStreamer.h - IA64 Target Streamer ------------*- C++ -*--===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This streamer emits the IA-64 unwind directives (.proc / .prologue /
// .save ar.pfs / .save rp / .fframe / .body / .restore sp / .endp) that GNU
// 'gas' assembles into the .IA_64.unwind / .IA_64.unwind_info sections. Those
// sections, not DWARF .eh_frame, are what gdb/libunwind read to walk an IA-64
// stack, so emitting them is what makes a backtrace work. The asm printer
// drives these calls off the frame-setup/destroy flags on the prologue and
// epilogue instructions.
//
// The asm streamer prints the directives for GNU as. The object streamer
// (IA64TargetELFStreamer) writes the sections itself. The base class does
// nothing, for the null streamer.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64TARGETSTREAMER_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64TARGETSTREAMER_H

#include "llvm/ADT/StringRef.h"
#include "llvm/MC/MCStreamer.h"

namespace llvm {

class formatted_raw_ostream;
class MCSymbol;

class IA64TargetStreamer : public MCTargetStreamer {
  virtual void anchor();

public:
  IA64TargetStreamer(MCStreamer &S);

  /// Open the unwind region for a procedure: ".proc <sym>".
  virtual void emitProc(const MCSymbol *Sym) {}
  /// Close it: ".endp <sym>". \p Sym can be null: ".endp".
  virtual void emitEndP(const MCSymbol *Sym) {}
  /// Begin the prologue region: ".prologue".
  virtual void emitPrologueDirective() {}
  /// Record that register \p Saved (ar.pfs, rp, pr, ar.lc, ar.unat or
  /// ar.fpsr) was saved to general register \p Reg: ".save <saved>, <reg>".
  virtual void emitSave(StringRef Saved, StringRef Reg) {}
  /// Record where ar.pfs (the caller's frame marker) was saved:
  /// ".save ar.pfs, <reg>".
  void emitSaveARPFS(StringRef Reg) { emitSave("ar.pfs", Reg); }
  /// Record where the return pointer (b0) was saved: ".save rp, <reg>".
  void emitSaveRP(StringRef Reg) { emitSave("rp", Reg); }
  /// Record the fixed memory-frame size in bytes: ".fframe <size>".
  virtual void emitFFrame(int64_t Size) {}
  /// End the prologue, begin the body region: ".body".
  virtual void emitBody() {}
  /// Snapshot the current unwind state under a label: ".label_state <n>".
  virtual void emitLabelState(unsigned N) {}
  /// Restore a snapshotted unwind state: ".copy_state <n>". Emitted before each
  /// '.restore sp' in a function with several epilogues, so gas re-opens the
  /// region the previous '.restore' closed.
  virtual void emitCopyState(unsigned N) {}
  /// Mark the point where sp is restored to its on-entry value: ".restore sp".
  /// \p ECount is the number of extra prologue regions that the epilogue
  /// also ends (".restore sp, <ecount>").
  virtual void emitRestoreSP(unsigned ECount = 0) {}
  /// Record that the previous stack pointer (psp) is in general register
  /// \p Reg from the next instruction on: ".vframe <reg>". A procedure with
  /// a frame of variable size uses it instead of ".fframe".
  virtual void emitVFrame(StringRef Reg) {}
  /// Record that preserved register \p Reg (r4 to r7) is spilled to memory:
  /// at sp + \p Offset (".spillsp <reg>, <offset>") or, if \p PSPRel, at
  /// psp - \p Offset (".spillpsp <reg>, <offset>").
  virtual void emitSpill(StringRef Reg, int64_t Offset, bool PSPRel) {}
  /// Name the personality routine of the procedure: ".personality <sym>".
  virtual void emitPersonality(const MCSymbol *Sym) {}
  /// Start the language-specific data of the procedure: ".handlerdata". The
  /// data up to ".endp" goes after the unwind information of the procedure.
  virtual void emitHandlerData() {}
  /// End the code of the procedure: the last instruction group ends here,
  /// and the labels after it (such as the end of the function) get their
  /// addresses. The text output has no directive for it.
  virtual void emitCodeEnd() {}

  /// The hooks of the exception tables (IA64Exception) call the directives
  /// above.
  void emitUnwindPersonality(const MCSymbol *Personality) override {
    emitPersonality(Personality);
  }
  void emitUnwindHandlerData() override { emitHandlerData(); }
  void emitUnwindEnd(const MCSymbol *Proc) override { emitEndP(Proc); }

  /// Start an explicit bundle: "{".
  virtual void emitBundleBegin() {}
  /// Set the template of the explicit bundle: ".mii" and the others.
  /// \p Code is the template code without stops.
  virtual void emitBundleTemplate(unsigned Code) {}
  /// End the explicit bundle: "}".
  virtual void emitBundleEnd() {}
  /// The number of instruction groups that the streamer ended by itself,
  /// such as at a label. The assembly parser uses it for its dependency
  /// checks. The text streamer ends no groups.
  virtual unsigned getGroupBreaks() { return 0; }
};

// Textual (.s) output for GNU gas.
class IA64TargetAsmStreamer : public IA64TargetStreamer {
  formatted_raw_ostream &OS;

public:
  IA64TargetAsmStreamer(MCStreamer &S, formatted_raw_ostream &OS);

  void emitProc(const MCSymbol *Sym) override;
  void emitEndP(const MCSymbol *Sym) override;
  void emitPrologueDirective() override;
  void emitSave(StringRef Saved, StringRef Reg) override;
  void emitFFrame(int64_t Size) override;
  void emitBody() override;
  void emitLabelState(unsigned N) override;
  void emitCopyState(unsigned N) override;
  void emitRestoreSP(unsigned ECount) override;
  void emitVFrame(StringRef Reg) override;
  void emitSpill(StringRef Reg, int64_t Offset, bool PSPRel) override;
  void emitPersonality(const MCSymbol *Sym) override;
  void emitHandlerData() override;
  void emitBundleBegin() override;
  void emitBundleTemplate(unsigned Code) override;
  void emitBundleEnd() override;
};

} // end namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64TARGETSTREAMER_H
