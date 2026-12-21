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
// Data, an alignment, a section change and the end of the file also end the
// instruction group. A label does not, as in GNU as: the streamer keeps the
// last bundle before the label (and the label) until the next event, so that
// a ';;' right after the label can still set the stop at the end of that
// bundle.
//
// The streamer also writes the unwind table (.IA_64.unwind) and the unwind
// information (.IA_64.unwind_info) of each procedure. An unwind directive
// applies to the slot of the next instruction, so the streamer gives each
// instruction a sequence number and resolves the times of the directives
// when it writes the bundles.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ELFSTREAMER_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ELFSTREAMER_H

#include "IA64MCCodeEmitter.h"
#include "IA64TargetStreamer.h"
#include "IA64UnwindInfo.h"
#include "llvm/ADT/DenseMap.h"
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
    /// The order of the instruction in the file.
    uint64_t Seq = 0;
    /// The slot need, for the packer.
    const IA64::SlotNeed &need() const { return Enc; }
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

  /// The last bundle before a label, not written yet. A ';;' after the label
  /// gives it a stop at its end. The labels wait with it.
  struct HeldBundle {
    const IA64::BundleTemplate *Template;
    int Assign[3];
    std::vector<Pending> Items;
    const MCSubtargetInfo *STI;
  };
  std::optional<HeldBundle> Held;
  SmallVector<std::pair<MCSymbol *, SMLoc>, 2> HeldLabels;
  /// Write the held bundle and then the labels that wait with it.
  void releaseHeld();
  /// Pack the kept instructions into bundles. With \p Hold, keep the last
  /// bundle in Held and do not end the group.
  void packBundles(bool Hold);

  /// The sequence number of the next instruction.
  uint64_t NextSeq = 0;
  /// The number of stops that flushBundles added. The assembly parser uses
  /// it to see the end of an instruction group.
  unsigned GroupBreaks = 0;
  /// The offset in the current section, if it is known. Each section starts
  /// at 0, and bundles, data and alignments move it.
  std::optional<uint64_t> CurOffset = 0;
  /// The offsets of the other sections.
  DenseMap<const MCSection *, std::optional<uint64_t>> SectionOffsets;

  /// The open procedure (between .proc and .endp).
  struct Procedure {
    IA64::UnwindProc Unwind;
    MCSection *Section;
    /// The offset of the procedure in its section.
    uint64_t Start;
    MCSymbol *Begin;
    /// The slot after the last instruction, from the procedure start.
    uint64_t NextFree = 0;
    /// Data of unknown size in the procedure prevents the slot counts.
    bool OffsetLost = false;
    /// The personality routine (.personality), or null.
    const MCSymbol *Personality = nullptr;
    /// After .handlerdata: the end of the procedure, and its unwind
    /// information, which .handlerdata wrote.
    MCSymbol *End = nullptr;
    MCSymbol *Info = nullptr;
  };
  std::optional<Procedure> Proc;

  /// Move the offset of the current section by \p Bytes, or make it unknown.
  void advance(std::optional<uint64_t> Bytes);
  /// Move the offset of the current section to alignment \p A, as an
  /// alignment directive that writes at most \p MaxBytes (0: no limit) does.
  void advanceToAlignment(Align A, unsigned MaxBytes);
  /// The slot of the current section offset from the procedure start.
  uint64_t procSlot() const { return (*CurOffset - Proc->Start) / 16 * 3; }
  /// Write the unwind information block of the open procedure, which ends
  /// at the current offset, and the personality routine after it. Leave the
  /// information section as the current section. Return the symbol of the
  /// block, or null after an error.
  MCSymbol *emitUnwindInfo();
  /// Write the unwind table entry of the open procedure, which ends at
  /// \p End and has the information block \p Info.
  void emitUnwindTableEntry(MCSymbol *End, MCSymbol *Info);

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

  /// Write the held bundle, then pack the kept instructions into bundles and
  /// write them. The last bundle ends with a stop: data, an alignment or a
  /// section change ends the instruction group.
  void flushBundles() {
    releaseHeld();
    packBundles(/*Hold=*/false);
  }
  /// The number of stops that flushBundles added.
  unsigned getGroupBreaks() const { return GroupBreaks; }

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

  /// True between .proc and .endp.
  bool inProc() const { return Proc.has_value(); }
  /// Start a procedure (.proc).
  void beginProc();
  /// End the procedure (.endp) and write its unwind information.
  void endProc();
  /// Record an unwind directive of the open procedure. It applies to the
  /// next instruction.
  void addUnwindEvent(IA64::UnwindProc::EventKind Kind, uint64_t Value = 0,
                      IA64::UnwindSaved Saved = IA64::UnwindSaved::PFS,
                      int64_t Offset = 0, bool PSPRel = false);
  /// Set the personality routine of the open procedure (.personality).
  void setPersonality(const MCSymbol *Sym);
  /// End the code of the open procedure and write its unwind information
  /// (.handlerdata). The data up to .endp goes after the information.
  void beginHandlerData();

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
/// instructions at the end of the file and forwards the unwind and bundle
/// directives to IA64ELFStreamer.
class IA64TargetELFStreamer : public IA64TargetStreamer {
  /// The object streamer.
  IA64ELFStreamer &getIA64Streamer();

public:
  /// Set the ELF header flags of the object (EF_IA_64_ABI64).
  IA64TargetELFStreamer(MCStreamer &S, const MCSubtargetInfo &STI);
  /// Write out the instructions that are kept at the end of the file.
  void finish() override;
  /// The number of stops that the object streamer added.
  unsigned getGroupBreaks() override;
  /// Forward the explicit-bundle directives to IA64ELFStreamer.
  void emitBundleBegin() override;
  void emitBundleTemplate(unsigned Code) override;
  void emitBundleEnd() override;

  /// Forward the unwind directives to IA64ELFStreamer.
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
  void emitCodeEnd() override;
};

/// Make the IA-64 object streamer.
MCELFStreamer *createIA64ELFStreamer(MCContext &Context,
                                     std::unique_ptr<MCAsmBackend> TAB,
                                     std::unique_ptr<MCObjectWriter> OW,
                                     std::unique_ptr<MCCodeEmitter> Emitter);

} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64ELFSTREAMER_H
