//===-- SuperHELFStreamer.h - SuperH ELF object streamer --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The ELF object streamer of SuperH. For the SH-5, it records the code
// ranges of each section (SHmedia code, SHcompact code and data), as GNU as
// does. A section with more than one range gets entries in the ".cranges"
// section and the flag SHF_SH5_ISA32_MIXED. A section with only SHmedia
// code gets the flag SHF_SH5_ISA32.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHELFSTREAMER_H
#define LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHELFSTREAMER_H

#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/MC/MCELFStreamer.h"
#include "llvm/MC/MCInstrInfo.h"
#include "llvm/MC/MCStreamer.h"

namespace llvm {

/// The target streamer of SuperH. The assembler parser tells it the mode of
/// the SH-5 (SHmedia or SHcompact).
class SuperHTargetStreamer : public MCTargetStreamer {
public:
  /// Make the target streamer of \p S.
  explicit SuperHTargetStreamer(MCStreamer &S) : MCTargetStreamer(S) {}

  /// Record that the next contents are SHmedia (\p SHmedia) or SHcompact
  /// code or data of the SH-5. Only the ELF object streamer uses this.
  virtual void setSH5Mode(bool SHmedia) {}
};

/// The ELF object streamer of SuperH.
class SuperHELFStreamer : public MCELFStreamer {
public:
  /// The contents types of a code range (GNU enum sh64_elf_cr_type).
  enum RangeType : uint16_t { CRNone, CRData, CRSHcompact, CRSHmedia };

  /// Make the streamer.
  SuperHELFStreamer(MCContext &Ctx, std::unique_ptr<MCAsmBackend> TAB,
                    std::unique_ptr<MCObjectWriter> OW,
                    std::unique_ptr<MCCodeEmitter> Emitter,
                    std::unique_ptr<const MCInstrInfo> MCII);
  ~SuperHELFStreamer() override;

  /// Record the mode of the SH-5 for the data that follows.
  void setSH5Mode(bool SHmedia) {
    IsSH5 = true;
    InSHmedia = SHmedia;
  }

  /// Emit a label. In SHmedia mode, mark a label in an executable section
  /// with STO_SH5_ISA32, as GNU as does.
  void emitLabel(MCSymbol *Symbol, SMLoc Loc = SMLoc()) override;

  /// Record the contents type of the instruction, then emit it.
  void emitInstruction(const MCInst &Inst, const MCSubtargetInfo &STI) override;
  /// Record a data range, then emit the data.
  void emitBytes(StringRef Data) override;
  void emitValueImpl(const MCExpr *Value, unsigned Size, SMLoc Loc) override;
  void emitFill(const MCExpr &NumBytes, uint64_t FillValue, SMLoc Loc) override;
  void emitFill(const MCExpr &NumValues, int64_t Size, int64_t Expr,
                SMLoc Loc) override;

  /// Write the ".cranges" entries and the section flags, and mark the
  /// aliases of SHmedia code labels. The target streamer calls this before
  /// the object file is written.
  void finishCodeRanges();

private:
  /// Mark each alias of an SHmedia code label (".set a, b", or an alias of
  /// a function) with STO_SH5_ISA32, as GNU as does. Without the mark, the
  /// linker gives the alias an even address, and a call through it runs
  /// the SHmedia code in SHcompact mode.
  void markSHmediaAliases();

  /// One code range: the labels at its start and its end, and its type.
  struct Range {
    MCSymbol *Start;
    MCSymbol *End;
    RangeType Type;
  };

  /// The open code range of a section.
  struct SectionState {
    MCSymbol *Start = nullptr;
    RangeType Type = CRNone;
    unsigned Closed = 0;
  };

  /// Start a range of type \p Type at the current position, if the current
  /// section has a range of another type. Close that range.
  void noteContents(RangeType Type);

  /// Record data: a data range in SHmedia mode, SHcompact contents in
  /// SHcompact mode.
  void noteData() { noteContents(InSHmedia ? CRData : CRSHcompact); }

  /// The instruction table, to find the SHmedia instructions.
  std::unique_ptr<const MCInstrInfo> MCII;
  bool IsSH5 = false;
  bool InSHmedia = false;
  bool Finishing = false;
  /// The closed ranges, in the order in which the assembler closed them.
  SmallVector<Range, 8> Ranges;
  DenseMap<MCSection *, SectionState> Sections;
  /// The sections in the order of their first contents.
  SmallVector<MCSection *, 8> SectionOrder;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_MCTARGETDESC_SUPERHELFSTREAMER_H
