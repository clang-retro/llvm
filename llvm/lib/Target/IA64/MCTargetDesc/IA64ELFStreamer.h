//===-- IA64ELFStreamer.h - IA-64 ELF object streamer -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The IA-64 object streamer keeps the instructions of the current code
// sequence and packs them into bundles. A ';;' (the STOP pseudo) ends an
// instruction group. A label, data, an alignment, a section change and the
// end of the file write the kept instructions out, because each of them needs
// the location counter at a bundle boundary.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ELFSTREAMER_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ELFSTREAMER_H

#include "IA64MCCodeEmitter.h"
#include "IA64TargetStreamer.h"
#include "llvm/MC/MCELFStreamer.h"
#include <optional>
#include <vector>

namespace llvm {

class IA64ELFStreamer : public MCELFStreamer {
  /// An instruction that waits for its bundle.
  struct Pending {
    IA64EncodedInst Enc;
    /// A stop follows this instruction.
    bool StopAfter = false;
  };
  std::vector<Pending> Queue;
  /// The subtarget of the kept instructions.
  const MCSubtargetInfo *QueueSTI = nullptr;

  /// True between '{' and '}': the kept instructions make one bundle.
  bool Explicit = false;
  /// The template code of the open explicit bundle, or -1.
  int ExplicitTemplate = -1;
  /// An explicit bundle after its '}'. It waits for a ';;' that sets the
  /// stop at its end.
  struct ClosedBundle {
    int Template;
    std::vector<Pending> Items;
    bool EndStop;
  };
  std::optional<ClosedBundle> Closed;

  /// Write one bundle of template \p T with the instructions of \p Work
  /// that \p Assign gives for each slot (-1 for a nop).
  void emitBundle(const IA64::BundleTemplate &T, const int Assign[3],
                  ArrayRef<Pending> Work, const MCSubtargetInfo &STI);
  /// Write the closed explicit bundle, if there is one.
  void emitClosedBundle();

  /// The code emitter of the assembler, which encodes the slots.
  IA64MCCodeEmitter &getIA64Emitter();

public:
  /// Make a streamer that writes to \p OW.
  IA64ELFStreamer(MCContext &Context, std::unique_ptr<MCAsmBackend> TAB,
                  std::unique_ptr<MCObjectWriter> OW,
                  std::unique_ptr<MCCodeEmitter> Emitter);

  /// Pack the kept instructions into bundles and write them. The last bundle
  /// ends with a stop, so that a ';;' that follows a label (the first
  /// instruction after it must start a new group) is always satisfied.
  void flushBundles();

  /// Encode \p Inst and keep it for the next bundle. A STOP pseudo marks a
  /// stop after the last kept instruction.
  void emitInstruction(const MCInst &Inst, const MCSubtargetInfo &STI) override;

  /// End the instruction group at the end of a section: the closed explicit
  /// bundle gets a stop at its end. (A sequence that flushBundles writes
  /// always ends with a stop.)
  void endGroup();

  /// Start an explicit bundle ('{').
  void beginExplicitBundle();
  /// Set the template of the explicit bundle (.mii and the others).
  void setExplicitTemplate(unsigned Code) { ExplicitTemplate = int(Code); }
  /// End the explicit bundle ('}').
  void endExplicitBundle();

  /// The overrides below write out the kept instructions first, then do the
  /// operation of MCELFStreamer: each one needs a bundle boundary.
  void emitLabel(MCSymbol *Symbol, SMLoc Loc = SMLoc()) override;
  void changeSection(MCSection *Section, uint32_t Subsection = 0) override;
  void emitBytes(StringRef Data) override;
  void emitValueImpl(const MCExpr *Value, unsigned Size,
                     SMLoc Loc = SMLoc()) override;
  using MCELFStreamer::emitFill;
  void emitFill(const MCExpr &NumBytes, uint64_t FillValue,
                SMLoc Loc = SMLoc()) override;
  void emitFill(const MCExpr &NumValues, int64_t Size, int64_t Expr,
                SMLoc Loc = SMLoc()) override;
  void emitValueToAlignment(Align Alignment, int64_t Fill = 0,
                            uint8_t FillLen = 1,
                            unsigned MaxBytesToEmit = 0) override;
  void emitCodeAlignment(Align Alignment, const MCSubtargetInfo &STI,
                         unsigned MaxBytesToEmit = 0) override;
};

/// The target streamer of the object path. It writes out the kept
/// instructions at the end of the file. The unwind directives have no effect
/// yet: the object file gets no .IA_64.unwind section.
class IA64TargetELFStreamer : public IA64TargetStreamer {
public:
  /// Set the ELF header flags of the object (EF_IA_64_ABI64).
  IA64TargetELFStreamer(MCStreamer &S, const MCSubtargetInfo &STI);
  /// Write out the instructions that are kept at the end of the file.
  void finish() override;
  /// Forward the explicit-bundle directives to IA64ELFStreamer.
  void emitBundleBegin() override;
  void emitBundleTemplate(unsigned Code) override;
  void emitBundleEnd() override;
};

/// Make the IA-64 object streamer.
MCELFStreamer *createIA64ELFStreamer(MCContext &Context,
                                     std::unique_ptr<MCAsmBackend> TAB,
                                     std::unique_ptr<MCObjectWriter> OW,
                                     std::unique_ptr<MCCodeEmitter> Emitter);

} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ELFSTREAMER_H
