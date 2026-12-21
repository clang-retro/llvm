//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//
//  The unwind cursor of IA-64 (Itanium).
//
//  The frames are described by the unwind tables of the Itanium Software
//  Conventions and Runtime Architecture Guide (chapter 11 and appendix B),
//  not by DWARF. The linker puts the table (.IA_64.unwind) in a segment of
//  type PT_IA_64_UNWIND. Each entry gives the start and the end of a
//  procedure and its unwind information block, as offsets from the base of
//  the segment that holds the code. The block has a header, the unwind
//  descriptors, and then, if the procedure has a personality routine, the
//  linkage table offset of the personality routine and the
//  language-specific data area (LSDA).
//
//  The descriptors tell where the procedure saves the registers of its
//  caller and when (at which instruction slot). To unwind a frame, the
//  cursor reads the descriptors up to the slot of the instruction pointer
//  of the frame, and then reads the saved values from the general
//  registers, the memory stack or the register stack backing store.
//
//  __unw_getcontext writes the stacked registers of all frames to the
//  backing store (flushrs), so the cursor reads stacked registers from
//  memory. A frame is identified by its ar.bsp, because a frame that does
//  not allocate stack memory has the stack pointer of its caller.
//
//  The table is found through the ELF program headers at __ehdr_start, so
//  the cursor unwinds frames of the program itself (a static program).
//
//===----------------------------------------------------------------------===//

#ifndef __UNWINDCURSOR_IA64_HPP__
#define __UNWINDCURSOR_IA64_HPP__

#if defined(_LIBUNWIND_SUPPORT_IA64_UNWIND)

#include <stdint.h>
#include <string.h>

#include "Registers.hpp"
#include "config.h"
#include "libunwind.h"

/// The ELF header of the program. The linker defines this symbol when the
/// headers are in a loaded segment. It is weak: without it, no frame has
/// unwind information.
extern "C" const char __ehdr_start[] __attribute__((weak));

namespace libunwind {
namespace ia64_unwind {

/// The registers that the unwind descriptors describe, in the order of the
/// tables below. F2 to F31 are f2 to f5 and f16 to f31.
enum Reg : uint8_t {
  kRegRP,
  kRegPFS,
  kRegPSP,
  kRegPR,
  kRegUNAT,
  kRegLC,
  kRegFPSR,
  kRegRNAT,
  kRegBSP,
  kRegBSPStore,
  kRegPriUNAT,
  kRegR4,
  kRegR7 = kRegR4 + 3,
  kRegB1,
  kRegB5 = kRegB1 + 4,
  kRegF2,
  kRegF5 = kRegF2 + 3,
  kRegF16,
  kRegF31 = kRegF16 + 15,
  kNumRegs,
  kRegNone = 0xff,
};

/// Where the procedure keeps the value of a register of its caller.
enum Where : uint8_t {
  kWhereNone,      ///< Not saved: the register keeps its value.
  kWhereGR,        ///< In general register val.
  kWhereFR,        ///< In floating-point register val.
  kWhereBR,        ///< In branch register val.
  kWhereSPRel,     ///< In memory at sp + val.
  kWherePSPRel,    ///< In memory at psp + val.
  kWhereSpillHome, ///< In the spill area; the address is not known yet.
  kWhereGRSave,    ///< In the next free register of the R2 grsave range.
};

/// The time of a save that never comes.
constexpr uint32_t kNever = 0xffffffffu;

/// The location of the value of one register.
struct RegInfo {
  int64_t val;
  uint32_t when;
  Where where;
};

/// The locations of all the registers.
struct RegState {
  RegInfo reg[kNumRegs];
};

/// Get the register of an "abreg" field (descriptors X1 to X4), or
/// kRegNone.
inline Reg decodeABReg(unsigned abreg) {
  if (abreg >= 4 && abreg <= 7)
    return Reg(kRegR4 + (abreg - 4));
  if (abreg >= 0x22 && abreg <= 0x25)
    return Reg(kRegF2 + (abreg - 0x22));
  if (abreg >= 0x30 && abreg <= 0x3f)
    return Reg(kRegF16 + (abreg - 0x30));
  if (abreg >= 0x41 && abreg <= 0x45)
    return Reg(kRegB1 + (abreg - 0x41));
  switch (abreg) {
  case 0x60:
    return kRegPR;
  case 0x61:
    return kRegPSP;
  case 0x62:
    return kRegPriUNAT;
  case 0x63:
    return kRegRP;
  case 0x64:
    return kRegBSP;
  case 0x65:
    return kRegBSPStore;
  case 0x66:
    return kRegRNAT;
  case 0x67:
    return kRegUNAT;
  case 0x68:
    return kRegFPSR;
  case 0x69:
    return kRegPFS;
  case 0x6a:
    return kRegLC;
  default:
    return kRegNone;
  }
}

/// Reads the unwind descriptors of one procedure up to a target slot and
/// gives the location of each saved register at that slot. The rules are
/// those of the software conventions, section 11.4.
class DescriptorParser {
public:
  /// Make a parser for the slot \p whenTarget (counted from the start of
  /// the procedure) of a frame whose predicates are \p pr.
  DescriptorParser(uint32_t whenTarget, uint64_t pr)
      : _whenTarget(whenTarget), _pr(pr) {
    for (RegInfo &r : _curr.reg)
      r = RegInfo{0, kNever, kWhereNone};
  }

  /// Read the descriptors in [\p p, \p end). Return false if they are not
  /// valid.
  bool parse(const uint8_t *p, const uint8_t *end);

  /// Get the location of register \p r at the target slot.
  const RegInfo &get(Reg r) const { return _curr.reg[r]; }

private:
  static constexpr int kMaxDepth = 8;
  static constexpr int kMaxLabels = 4;

  RegState _curr;
  /// The states of the enclosing prologue regions (see push and pop).
  RegState _stack[kMaxDepth];
  int _depth = 0;
  /// The states that .label_state recorded.
  struct Label {
    uint64_t label;
    int depth;
    RegState state;
  } _labels[kMaxLabels];
  int _numLabels = 0;

  uint32_t _whenTarget;
  uint64_t _pr;
  uint32_t _regionStart = 0;
  uint32_t _regionLen = 0;
  bool _inBody = false;
  bool _firstRegion = true;
  bool _done = false;
  bool _anySpills = false;
  bool _bad = false;
  uint32_t _epilogueStart = kNever;
  uint64_t _epilogueCount = 0;
  unsigned _grSaveLoc = 0;
  int64_t _spillOffset = 0x10;
  const uint8_t *_imask = nullptr;

  /// The time of an implicit save: the last slot of the prologue region.
  uint32_t endOfPrologue() const {
    return _regionStart + (_regionLen ? _regionLen - 1 : 0);
  }
  /// The time of a save at slot \p t of the region.
  uint32_t timeOf(uint64_t t) const {
    uint64_t last = _regionLen ? _regionLen - 1 : 0;
    return _regionStart + static_cast<uint32_t>(t < last ? t : last);
  }
  void setReg(Reg r, Where where, uint32_t when, int64_t val) {
    if (r == kRegNone)
      return;
    _curr.reg[r] = RegInfo{val, when, where};
  }
  void push() {
    if (_depth == kMaxDepth) {
      _bad = true;
      return;
    }
    _stack[_depth++] = _curr;
  }
  void pop() {
    if (_depth == 0) {
      _bad = true;
      return;
    }
    _curr = _stack[--_depth];
  }

  void regionHeader(bool body, uint64_t rlen, unsigned mask, unsigned grsave);
  void finishPrologue();
  void spillNextWhen(Reg *next, Reg last, uint32_t t);
  void allocSpillArea(int64_t *off, int64_t size, Reg lo, Reg hi);
  bool isActive(unsigned qp, uint64_t t) const {
    if (_whenTarget <= timeOf(t))
      return false;
    return qp == 0 || ((_pr >> qp) & 1) != 0;
  }
  void spillReg(unsigned qp, uint64_t t, unsigned abreg, unsigned x,
                unsigned ytreg);
  void spillMem(unsigned qp, uint64_t t, unsigned abreg, uint64_t off,
                bool spRel);
  void labelState(uint64_t label);
  void copyState(uint64_t label);
  const uint8_t *decodeOne(const uint8_t *p, const uint8_t *end);
};

/// Read a ULEB128 value at \p *p, not past \p end.
inline uint64_t readULEB(const uint8_t **p, const uint8_t *end) {
  uint64_t result = 0;
  unsigned shift = 0;
  while (*p < end) {
    uint8_t b = *(*p)++;
    if (shift < 64)
      result |= static_cast<uint64_t>(b & 0x7f) << shift;
    shift += 7;
    if ((b & 0x80) == 0)
      break;
  }
  return result;
}

inline void DescriptorParser::regionHeader(bool body, uint64_t rlen,
                                           unsigned mask, unsigned grsave) {
  if (!(_inBody || _firstRegion))
    finishPrologue();
  _firstRegion = false;

  // The target is in the region that ends here.
  if (_whenTarget < _regionStart + _regionLen) {
    _done = true;
    return;
  }

  uint32_t start = _regionStart + _regionLen;
  for (uint64_t i = 0; i < _epilogueCount; ++i)
    pop();
  _epilogueCount = 0;
  _epilogueStart = kNever;

  _regionStart = start;
  _regionLen = static_cast<uint32_t>(rlen);
  _inBody = body;

  if (!body) {
    // The padding after the descriptors reads as empty prologue regions.
    // They save nothing, so do not keep their state.
    if (rlen != 0)
      push();
    static const Reg saveOrder[4] = {kRegRP, kRegPFS, kRegPSP, kRegPR};
    for (Reg r : saveOrder) {
      if (mask & 0x8)
        setReg(r, kWhereGR, endOfPrologue(), grsave++);
      mask <<= 1;
    }
    _grSaveLoc = grsave;
    _anySpills = false;
    _imask = nullptr;
    _spillOffset = 0x10; // The spill area ends at psp + 16.
  }
}

inline void DescriptorParser::spillNextWhen(Reg *next, Reg last, uint32_t t) {
  for (unsigned r = *next; r <= last; ++r) {
    if (_curr.reg[r].where == kWhereSpillHome) {
      _curr.reg[r].when = t;
      *next = Reg(r + 1);
      return;
    }
  }
}

inline void DescriptorParser::allocSpillArea(int64_t *off, int64_t size,
                                             Reg lo, Reg hi) {
  // The spill area holds the registers from the highest down.
  for (int r = hi; r >= lo; --r) {
    if (_curr.reg[r].where == kWhereSpillHome) {
      _curr.reg[r].where = kWherePSPRel;
      *off -= size;
      _curr.reg[r].val = *off;
    }
  }
}

inline void DescriptorParser::finishPrologue() {
  // The registers that P7 gives a time for but no place go into the R2
  // grsave registers, in this order.
  static const Reg saveOrder[4] = {kRegRP, kRegPFS, kRegPSP, kRegPR};
  for (Reg r : saveOrder) {
    if (_curr.reg[r].where == kWhereGRSave) {
      _curr.reg[r].where = kWhereGR;
      _curr.reg[r].val = _grSaveLoc++;
    }
  }

  // The imask (P4) gives the slot of each spill to the spill area: two
  // bits for each slot of the region (1: fr, 2: gr, 3: br).
  if (_imask != nullptr) {
    Reg next[3] = {kRegF2, kRegR4, kRegB1};
    static const Reg last[3] = {kRegF31, kRegR7, kRegB5};
    uint8_t mask = 0;
    const uint8_t *cp = _imask;
    for (uint32_t t = 0; t < _regionLen; ++t) {
      if ((t & 3) == 0)
        mask = *cp++;
      unsigned kind = (mask >> (2 * (3 - (t & 3)))) & 3;
      if (kind > 0)
        spillNextWhen(&next[kind - 1], last[kind - 1], _regionStart + t);
    }
  }

  if (_anySpills) {
    int64_t off = _spillOffset;
    allocSpillArea(&off, 16, kRegF2, kRegF31);
    allocSpillArea(&off, 8, kRegB1, kRegB5);
    allocSpillArea(&off, 8, kRegR4, kRegR7);
  }
}

inline void DescriptorParser::spillReg(unsigned qp, uint64_t t, unsigned abreg,
                                       unsigned x, unsigned ytreg) {
  if (!isActive(qp, t))
    return;
  Where where = kWhereGR;
  if (x)
    where = kWhereBR;
  else if (ytreg & 0x80)
    where = kWhereFR;
  setReg(decodeABReg(abreg), where, timeOf(t), ytreg & 0x7f);
}

inline void DescriptorParser::spillMem(unsigned qp, uint64_t t, unsigned abreg,
                                       uint64_t off, bool spRel) {
  if (!isActive(qp, t))
    return;
  if (spRel)
    setReg(decodeABReg(abreg), kWhereSPRel, timeOf(t),
           4 * static_cast<int64_t>(off));
  else
    setReg(decodeABReg(abreg), kWherePSPRel, timeOf(t),
           0x10 - 4 * static_cast<int64_t>(off));
}

inline void DescriptorParser::labelState(uint64_t label) {
  if (_numLabels == kMaxLabels) {
    _bad = true;
    return;
  }
  _labels[_numLabels++] = Label{label, _depth, _curr};
}

inline void DescriptorParser::copyState(uint64_t label) {
  for (int i = _numLabels - 1; i >= 0; --i) {
    if (_labels[i].label == label) {
      _curr = _labels[i].state;
      _depth = _labels[i].depth;
      return;
    }
  }
  _bad = true;
}

/// Decode the descriptor at \p p and apply it. Return the address of the
/// next descriptor.
inline const uint8_t *DescriptorParser::decodeOne(const uint8_t *p,
                                                  const uint8_t *end) {
  auto byte = [&]() -> unsigned { return p < end ? *p++ : (_bad = true, 0); };
  auto uleb = [&]() { return readULEB(&p, end); };

  unsigned code = *p++;

  // Region headers: the same in prologue and body regions.
  if ((code & 0xc0) == 0x00) { // R1
    regionHeader((code & 0x20) != 0, code & 0x1f, 0, 0);
    return p;
  }
  if ((code & 0xe0) == 0x40) { // R2
    unsigned b1 = byte();
    unsigned mask = ((code & 0x7) << 1) | ((b1 >> 7) & 1);
    unsigned grsave = b1 & 0x7f;
    uint64_t rlen = uleb();
    regionHeader(false, rlen, mask, grsave);
    return p;
  }
  if ((code & 0xe0) == 0x60) { // R3
    uint64_t rlen = uleb();
    regionHeader((code & 0x3) == 1, rlen, 0, 0);
    return p;
  }

  // The X descriptors: the same in prologue and body regions.
  auto decodeX = [&](unsigned kind) {
    switch (kind) {
    case 1: { // X1: spill_psprel, spill_sprel
      unsigned b1 = byte();
      uint64_t t = uleb();
      uint64_t off = uleb();
      spillMem(0, t, b1 & 0x7f, off, (b1 & 0x80) != 0);
      break;
    }
    case 2: { // X2: restore, spill_reg
      unsigned b1 = byte(), b2 = byte();
      uint64_t t = uleb();
      if ((b1 & 0x80) == 0 && b2 == 0) {
        if (isActive(0, t))
          setReg(decodeABReg(b1 & 0x7f), kWhereNone, kNever, 0);
      } else {
        spillReg(0, t, b1 & 0x7f, (b1 >> 7) & 1, b2);
      }
      break;
    }
    case 3: { // X3: spill_psprel_p, spill_sprel_p
      unsigned b1 = byte(), b2 = byte();
      uint64_t t = uleb();
      uint64_t off = uleb();
      spillMem(b1 & 0x3f, t, b2 & 0x7f, off, (b1 & 0x80) != 0);
      break;
    }
    case 4: { // X4: restore_p, spill_reg_p
      unsigned b1 = byte(), b2 = byte(), b3 = byte();
      uint64_t t = uleb();
      unsigned qp = b1 & 0x3f;
      if ((b2 & 0x80) == 0 && b3 == 0) {
        if (isActive(qp, t))
          setReg(decodeABReg(b2 & 0x7f), kWhereNone, kNever, 0);
      } else {
        spillReg(qp, t, b2 & 0x7f, (b2 >> 7) & 1, b3);
      }
      break;
    }
    default:
      _bad = true;
      break;
    }
  };

  if (_inBody) {
    switch (code >> 5) {
    case 4:
    case 5: // B1: label_state, copy_state
      if (code & 0x20)
        copyState(code & 0x1f);
      else
        labelState(code & 0x1f);
      return p;
    case 6: { // B2: epilogue
      uint64_t t = uleb();
      _epilogueStart = _regionStart + _regionLen - 1 - static_cast<uint32_t>(t);
      _epilogueCount = (code & 0x1f) + 1;
      return p;
    }
    default: // 7: B3, B4, X1 to X4
      if ((code & 0x10) == 0) { // B3: epilogue
        uint64_t t = uleb();
        uint64_t ecount = uleb();
        _epilogueStart =
            _regionStart + _regionLen - 1 - static_cast<uint32_t>(t);
        _epilogueCount = ecount + 1;
      } else if ((code & 0x07) == 0) { // B4: label_state, copy_state
        uint64_t label = uleb();
        if (code & 0x08)
          copyState(label);
        else
          labelState(label);
      } else {
        decodeX(code & 0x7);
      }
      return p;
    }
  }

  switch (code >> 5) {
  case 4: { // P1: br_mem
    for (unsigned i = 0; i < 5; ++i)
      if (code & (1u << i)) {
        setReg(Reg(kRegB1 + i), kWhereSpillHome, endOfPrologue(), 0);
        _anySpills = true;
      }
    return p;
  }
  case 5: {
    if ((code & 0x10) == 0) { // P2: br_gr
      unsigned b1 = byte();
      unsigned mask = ((code & 0xf) << 1) | ((b1 >> 7) & 1);
      unsigned gr = b1 & 0x7f;
      for (unsigned i = 0; i < 5; ++i)
        if (mask & (1u << i))
          setReg(Reg(kRegB1 + i), kWhereGR, endOfPrologue(), gr++);
    } else if ((code & 0x08) == 0) { // P3: <reg>_gr, rp_br
      unsigned b1 = byte();
      unsigned r = ((code & 0x7) << 1) | ((b1 >> 7) & 1);
      unsigned dst = b1 & 0x7f;
      static const Reg p3Regs[12] = {kRegPSP,  kRegRP,      kRegPFS, kRegPR,
                                     kRegUNAT, kRegLC,      kRegRP,  kRegRNAT,
                                     kRegBSP,  kRegBSPStore, kRegFPSR,
                                     kRegPriUNAT};
      if (r >= 12) {
        _bad = true;
        return p;
      }
      setReg(p3Regs[r], r == 6 ? kWhereBR : kWhereGR, endOfPrologue(), dst);
    } else if ((code & 0x7) == 0) { // P4: spill_mask
      _imask = p;
      p += (static_cast<uint64_t>(_regionLen) * 2 + 7) / 8;
      if (p > end)
        _bad = true;
    } else if ((code & 0x7) == 1) { // P5: frgr_mem
      unsigned b1 = byte(), b2 = byte(), b3 = byte();
      unsigned grmask = (b1 >> 4) & 0xf;
      unsigned frmask = ((b1 & 0xf) << 16) | (b2 << 8) | b3;
      for (unsigned i = 0; i < 4; ++i)
        if (grmask & (1u << i))
          setReg(Reg(kRegR4 + i), kWhereSpillHome, endOfPrologue(), 0);
      for (unsigned i = 0; i < 20; ++i)
        if (frmask & (1u << i))
          setReg(Reg(kRegF2 + i), kWhereSpillHome, endOfPrologue(), 0);
      _anySpills = true;
    } else {
      _bad = true;
    }
    return p;
  }
  case 6: { // P6: fr_mem, gr_mem
    Reg base = (code & 0x10) ? kRegR4 : kRegF2;
    for (unsigned i = 0; i < 4; ++i)
      if (code & (1u << i)) {
        setReg(Reg(base + i), kWhereSpillHome, endOfPrologue(), 0);
        _anySpills = true;
      }
    return p;
  }
  default: // 7: P7 to P10, X1 to X4
    break;
  }

  if ((code & 0x10) == 0) { // P7
    unsigned r = code & 0xf;
    uint64_t t = uleb();
    // Odd r other than 1 and 3: <reg>_psprel. Even r from 4: <reg>_when.
    static const Reg p7Regs[16] = {kRegPSP,  kRegPSP,  kRegNone, kRegPSP,
                                   kRegRP,   kRegRP,   kRegPFS,  kRegPFS,
                                   kRegPR,   kRegPR,   kRegLC,   kRegLC,
                                   kRegUNAT, kRegUNAT, kRegFPSR, kRegFPSR};
    switch (r) {
    case 0: { // mem_stack_f: a frame of fixed size (in 16-byte units)
      uint64_t size = uleb();
      setReg(kRegPSP, kWhereNone, timeOf(t), static_cast<int64_t>(16 * size));
      break;
    }
    case 1: // mem_stack_v: a frame of variable size (psp_gr or psp_sprel)
      _curr.reg[kRegPSP].when = timeOf(t);
      break;
    case 2: // spill_base: t is the psp offset of the spill area
      _spillOffset = 0x10 - 4 * static_cast<int64_t>(t);
      break;
    case 3: // psp_sprel
      setReg(kRegPSP, kWhereSPRel, endOfPrologue(),
             4 * static_cast<int64_t>(t));
      break;
    default:
      if (r & 1) {
        setReg(p7Regs[r], kWherePSPRel, endOfPrologue(),
               0x10 - 4 * static_cast<int64_t>(t));
      } else {
        RegInfo &ri = _curr.reg[p7Regs[r]];
        if (ri.where == kWhereNone)
          ri.where = kWhereGRSave;
        ri.when = timeOf(t);
      }
      break;
    }
    return p;
  }

  switch (code & 0xf) {
  case 0x0: { // P8
    unsigned r = byte();
    uint64_t t = uleb();
    auto sprel = [&](Reg reg) {
      setReg(reg, kWhereSPRel, endOfPrologue(), 4 * static_cast<int64_t>(t));
    };
    auto psprel = [&](Reg reg) {
      setReg(reg, kWherePSPRel, endOfPrologue(),
             0x10 - 4 * static_cast<int64_t>(t));
    };
    auto when = [&](Reg reg) {
      RegInfo &ri = _curr.reg[reg];
      if (ri.where == kWhereNone)
        ri.where = kWhereGRSave;
      ri.when = timeOf(t);
    };
    switch (r) {
    case 1: sprel(kRegRP); break;
    case 2: sprel(kRegPFS); break;
    case 3: sprel(kRegPR); break;
    case 4: sprel(kRegLC); break;
    case 5: sprel(kRegUNAT); break;
    case 6: sprel(kRegFPSR); break;
    case 7: when(kRegBSP); break;
    case 8: psprel(kRegBSP); break;
    case 9: sprel(kRegBSP); break;
    case 10: when(kRegBSPStore); break;
    case 11: psprel(kRegBSPStore); break;
    case 12: sprel(kRegBSPStore); break;
    case 13: when(kRegRNAT); break;
    case 14: psprel(kRegRNAT); break;
    case 15: sprel(kRegRNAT); break;
    case 16: // priunat_when_gr
    case 19: // priunat_when_mem
      _curr.reg[kRegPriUNAT].when = timeOf(t);
      break;
    case 17: psprel(kRegPriUNAT); break;
    case 18: sprel(kRegPriUNAT); break;
    default: _bad = true; break;
    }
    return p;
  }
  case 0x1: { // P9: gr_gr
    unsigned b1 = byte(), b2 = byte();
    unsigned mask = b1 & 0xf;
    unsigned gr = b2 & 0x7f;
    for (unsigned i = 0; i < 4; ++i)
      if (mask & (1u << i))
        setReg(Reg(kRegR4 + i), kWhereGR, endOfPrologue(), gr++);
    return p;
  }
  case 0xf: // P10: abi (a signal frame or an interrupt frame)
    byte();
    byte();
    return p;
  case 0x9:
    decodeX(1);
    return p;
  case 0xa:
    decodeX(2);
    return p;
  case 0xb:
    decodeX(3);
    return p;
  case 0xc:
    decodeX(4);
    return p;
  default:
    _bad = true;
    return p;
  }
}

inline bool DescriptorParser::parse(const uint8_t *p, const uint8_t *end) {
  while (!_done && !_bad && p < end)
    p = decodeOne(p, end);
  if (_bad)
    return false;
  // A prologue region at the end of the descriptors has no region header
  // after it that finishes it.
  if (!_done && !_inBody && !_firstRegion)
    finishPrologue();

  if (_whenTarget > _epilogueStart) {
    // The epilogue has restored sp, so the frame has no memory stack and
    // the values below psp + 16 are gone.
    _curr.reg[kRegPSP] = RegInfo{0, kNever, kWhereNone};
    for (RegInfo &r : _curr.reg)
      if ((r.where == kWherePSPRel && r.val <= 0x10) ||
          r.where == kWhereSPRel)
        r = RegInfo{0, kNever, kWhereNone};
  }
  return true;
}

/// The ELF structures that the cursor reads (ELF-64).
struct Elf64Ehdr {
  unsigned char e_ident[16];
  uint16_t e_type;
  uint16_t e_machine;
  uint32_t e_version;
  uint64_t e_entry;
  uint64_t e_phoff;
  uint64_t e_shoff;
  uint32_t e_flags;
  uint16_t e_ehsize;
  uint16_t e_phentsize;
  uint16_t e_phnum;
  uint16_t e_shentsize;
  uint16_t e_shnum;
  uint16_t e_shstrndx;
};

struct Elf64Phdr {
  uint32_t p_type;
  uint32_t p_flags;
  uint64_t p_offset;
  uint64_t p_vaddr;
  uint64_t p_paddr;
  uint64_t p_filesz;
  uint64_t p_memsz;
  uint64_t p_align;
};

constexpr uint32_t kPTLoad = 1;
constexpr uint32_t kPTIA64Unwind = 0x70000001;

/// One entry of the unwind table: offsets from the segment base.
struct TableEntry {
  uint64_t start;
  uint64_t end;
  uint64_t info;
};

/// The procedure that holds an address, and its unwind information.
struct ProcInfo {
  uint64_t segBase = 0;
  uint64_t start = 0; ///< The address of the first bundle.
  uint64_t end = 0;   ///< The address after the last bundle.
  /// The unwind information block, or 0 if the procedure has none.
  uint64_t info = 0;
  uint64_t infoSize = 0;
  uint64_t handler = 0; ///< The function descriptor of the personality.
  uint64_t lsda = 0;
};

/// Find the procedure that holds \p addr. \p gp is the global pointer of
/// the program, for the address of the personality routine.
inline bool findProc(uint64_t addr, uint64_t gp, ProcInfo *pi) {
  const Elf64Ehdr *eh = reinterpret_cast<const Elf64Ehdr *>(__ehdr_start);
  if (eh == nullptr)
    return false;
  const char *phBase = __ehdr_start + eh->e_phoff;

  // The load bias: 0 for a program that is not position independent.
  uint64_t bias = 0;
  for (unsigned i = 0; i < eh->e_phnum; ++i) {
    const Elf64Phdr *ph =
        reinterpret_cast<const Elf64Phdr *>(phBase + i * eh->e_phentsize);
    if (ph->p_type == kPTLoad && ph->p_offset == 0) {
      bias = reinterpret_cast<uint64_t>(__ehdr_start) - ph->p_vaddr;
      break;
    }
  }

  // The segment base: the start of the loaded segment that holds addr.
  uint64_t segBase = 0;
  bool found = false;
  const Elf64Phdr *unwind = nullptr;
  for (unsigned i = 0; i < eh->e_phnum; ++i) {
    const Elf64Phdr *ph =
        reinterpret_cast<const Elf64Phdr *>(phBase + i * eh->e_phentsize);
    if (ph->p_type == kPTIA64Unwind)
      unwind = ph;
    else if (ph->p_type == kPTLoad && addr >= ph->p_vaddr + bias &&
             addr < ph->p_vaddr + bias + ph->p_memsz) {
      segBase = ph->p_vaddr + bias;
      found = true;
    }
  }
  if (!found || unwind == nullptr)
    return false;

  // A binary search of the table, which the linker sorts by start.
  const TableEntry *table =
      reinterpret_cast<const TableEntry *>(unwind->p_vaddr + bias);
  size_t lo = 0, hi = unwind->p_memsz / sizeof(TableEntry);
  uint64_t off = addr - segBase;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    if (off < table[mid].start)
      hi = mid;
    else if (off >= table[mid].end)
      lo = mid + 1;
    else {
      pi->segBase = segBase;
      pi->start = segBase + table[mid].start;
      pi->end = segBase + table[mid].end;
      pi->info = table[mid].info ? segBase + table[mid].info : 0;
      pi->infoSize = 0;
      pi->handler = 0;
      pi->lsda = 0;
      if (pi->info == 0)
        return true;
      uint64_t header = *reinterpret_cast<const uint64_t *>(pi->info);
      uint64_t length = 8 * (header & 0xffffffffu);
      pi->infoSize = 8 + length;
      // The E (exception) and U (cleanup) handler flags.
      if ((header >> 32) & 3) {
        int64_t ltoff =
            *reinterpret_cast<const int64_t *>(pi->info + 8 + length);
        pi->handler = *reinterpret_cast<const uint64_t *>(gp + ltoff);
        pi->lsda = pi->info + 8 + length + 8;
      }
      return true;
    }
  }
  return false;
}

} // namespace ia64_unwind

/// The unwind cursor of IA-64. It replaces the DWARF cursor: UnwindCursor
/// with the IA-64 registers is this class.
template <typename A>
class UnwindCursor<A, Registers_ia64> : public AbstractUnwindCursor {
  typedef typename A::pint_t pint_t;

public:
  UnwindCursor(unw_context_t *context, A &as);
  UnwindCursor(A &as, void *threadArg);
  virtual ~UnwindCursor() {}
  virtual bool validReg(int);
  virtual unw_word_t getReg(int);
  virtual void setReg(int, unw_word_t);
  virtual bool validFloatReg(int) { return false; }
  virtual unw_fpreg_t getFloatReg(int) {
    _LIBUNWIND_ABORT("ia64 float registers are not available as double");
  }
  virtual void setFloatReg(int, unw_fpreg_t) {
    _LIBUNWIND_ABORT("ia64 float registers are not available as double");
  }
  virtual int step(bool stage2 = false);
  virtual void getInfo(unw_proc_info_t *);
  virtual void jumpto();
  virtual bool isSignalFrame() { return false; }
  virtual bool getFunctionName(char *, size_t, unw_word_t *) { return false; }
  virtual void setInfoBasedOnIPRegister(bool isReturnAddress = false);
  virtual const char *getRegisterName(int num) {
    return Registers_ia64::getRegisterName(num);
  }

  /// The placement new of libunwind.cpp: libunwind does not use the C++
  /// library.
  static void *operator new(size_t, UnwindCursor<A, Registers_ia64> *p) {
    return p;
  }
  /// The matching placement delete (it does nothing).
  void operator delete(void *, size_t) {}

private:
  /// Read the 8-byte word at \p addr.
  uint64_t load(uint64_t addr) { return _addressSpace.get64(addr); }
  /// Read general register \p gr of the current frame. Return false if the
  /// cursor does not know its value.
  bool readGR(unsigned gr, uint64_t *value);
  /// Read the value that location \p ri gives. \p sp and \p psp are the
  /// stack pointer and the previous stack pointer of the frame.
  bool readLocation(const ia64_unwind::RegInfo &ri, uint64_t sp, uint64_t psp,
                    uint64_t *value);

  A &_addressSpace;
  Registers_ia64 _registers;
  ia64_unwind::ProcInfo _proc;
  bool _haveProc = false;
};

template <typename A>
UnwindCursor<A, Registers_ia64>::UnwindCursor(unw_context_t *context, A &as)
    : _addressSpace(as), _registers(context) {
  static_assert((check_fit<UnwindCursor<A, Registers_ia64>,
                           unw_cursor_t>::does_fit),
                "UnwindCursor<Registers_ia64> does not fit in unw_cursor_t");
}

template <typename A>
UnwindCursor<A, Registers_ia64>::UnwindCursor(A &as, void *)
    : _addressSpace(as) {
  _LIBUNWIND_ABORT("ia64 remote unwinding is not supported");
}

template <typename A>
bool UnwindCursor<A, Registers_ia64>::validReg(int regNum) {
  return _registers.validRegister(regNum);
}

template <typename A>
unw_word_t UnwindCursor<A, Registers_ia64>::getReg(int regNum) {
  return static_cast<unw_word_t>(_registers.getRegister(regNum));
}

template <typename A>
void UnwindCursor<A, Registers_ia64>::setReg(int regNum, unw_word_t value) {
  _registers.setRegister(regNum, value);
}

template <typename A>
void UnwindCursor<A, Registers_ia64>::setInfoBasedOnIPRegister(bool) {
  // Each instruction pointer of a frame is a return address: the bundle
  // after the call. A call at the end of a procedure returns to the next
  // procedure, so find the procedure of the address before.
  uint64_t ip = _registers.getIP();
  _haveProc = ip != 0 &&
              ia64_unwind::findProc(ip - 1, _registers._registers.__gp, &_proc);
}

template <typename A>
void UnwindCursor<A, Registers_ia64>::getInfo(unw_proc_info_t *info) {
  memset(info, 0, sizeof(*info));
  if (!_haveProc)
    return;
  info->start_ip = _proc.start;
  info->end_ip = _proc.end;
  info->lsda = _proc.lsda;
  info->handler = _proc.handler;
  // info->gp stays 0: UnwindLevel1 reads it as an adjustment of sp.
  info->unwind_info = _proc.info;
  info->unwind_info_size = static_cast<uint32_t>(_proc.infoSize);
  info->extra = _proc.segBase;
}

template <typename A>
bool UnwindCursor<A, Registers_ia64>::readGR(unsigned gr, uint64_t *value) {
  const Registers_ia64::ia64_thread_state_t &s = _registers._registers;
  if (gr >= 32) {
    // A stacked register of the frame, in the backing store.
    uint64_t sof = s.__pfs & 0x7f;
    if (gr - 32 >= sof)
      return false;
    *value = load(ia64_rse::skipRegs(_registers.getBSP(), gr - 32));
    return true;
  }
  switch (gr) {
  case 1:
    *value = s.__gp;
    return true;
  case 4:
  case 5:
  case 6:
  case 7:
    *value = s.__r[gr - 4];
    return true;
  case 12:
    *value = s.__sp;
    return true;
  case 13:
    *value = s.__tp;
    return true;
  default:
    return false;
  }
}

template <typename A>
bool UnwindCursor<A, Registers_ia64>::readLocation(
    const ia64_unwind::RegInfo &ri, uint64_t sp, uint64_t psp,
    uint64_t *value) {
  using namespace ia64_unwind;
  switch (ri.where) {
  case kWhereGR:
    return readGR(static_cast<unsigned>(ri.val), value);
  case kWhereBR:
    if (ri.val >= 1 && ri.val <= 5) {
      *value = _registers._registers.__b[ri.val - 1];
      return true;
    }
    return false;
  case kWhereSPRel:
    *value = load(sp + static_cast<uint64_t>(ri.val));
    return true;
  case kWherePSPRel:
    *value = load(psp + static_cast<uint64_t>(ri.val));
    return true;
  default:
    return false;
  }
}

template <typename A>
int UnwindCursor<A, Registers_ia64>::step(bool) {
  using namespace ia64_unwind;
  if (!_haveProc || _proc.info == 0)
    return UNW_STEP_END;

  Registers_ia64::ia64_thread_state_t &s = _registers._registers;
  uint64_t header = load(_proc.info);
  if ((header >> 48) != 1)
    return UNW_EBADVERSION;

  // The slot of the instruction pointer, from the start of the procedure.
  uint64_t ip = s.__ip;
  uint32_t whenTarget =
      static_cast<uint32_t>(3 * (((ip & ~0xfULL) - _proc.start) / 16) +
                            (ip & 0xf));

  DescriptorParser parser(whenTarget, s.__pr);
  const uint8_t *desc = reinterpret_cast<const uint8_t *>(_proc.info + 8);
  if (!parser.parse(desc, desc + (_proc.infoSize - 8)))
    return UNW_EINVAL;

  auto effective = [&](Reg r) {
    const RegInfo &ri = parser.get(r);
    return ri.where != kWhereNone && ri.where != kWhereSpillHome &&
           ri.where != kWhereGRSave && ri.when < whenTarget;
  };

  // The previous stack pointer: the stack pointer of the caller.
  uint64_t sp = s.__sp;
  uint64_t psp = sp;
  const RegInfo &pspInfo = parser.get(kRegPSP);
  if (pspInfo.where == kWhereNone) {
    if (pspInfo.val != 0 && pspInfo.when < whenTarget)
      psp = sp + static_cast<uint64_t>(pspInfo.val); // mem_stack_f
  } else if (pspInfo.when < whenTarget) {
    // mem_stack_v: psp is in a register or in memory.
    if (!readLocation(pspInfo, sp, sp, &psp))
      return UNW_EBADFRAME;
  }

  // The return address and the frame marker of the caller. A procedure
  // that calls another one always saves them.
  uint64_t rp, pfs;
  if (!effective(kRegRP) || !readLocation(parser.get(kRegRP), sp, psp, &rp))
    return UNW_STEP_END;
  if (!effective(kRegPFS) || !readLocation(parser.get(kRegPFS), sp, psp, &pfs))
    return UNW_STEP_END;

  // The preserved registers that the procedure saved.
  Registers_ia64::ia64_thread_state_t caller = s;
  struct Simple {
    Reg reg;
    uint64_t *slot;
  };
  const Simple simple[] = {
      {kRegPR, &caller.__pr},     {kRegUNAT, &caller.__unat},
      {kRegLC, &caller.__lc},     {kRegFPSR, &caller.__fpsr},
      {kRegRNAT, &caller.__rnat}, {Reg(kRegR4 + 0), &caller.__r[0]},
      {Reg(kRegR4 + 1), &caller.__r[1]}, {Reg(kRegR4 + 2), &caller.__r[2]},
      {Reg(kRegR4 + 3), &caller.__r[3]}, {Reg(kRegB1 + 0), &caller.__b[0]},
      {Reg(kRegB1 + 1), &caller.__b[1]}, {Reg(kRegB1 + 2), &caller.__b[2]},
      {Reg(kRegB1 + 3), &caller.__b[3]}, {Reg(kRegB1 + 4), &caller.__b[4]},
  };
  for (const Simple &e : simple)
    if (effective(e.reg) &&
        !readLocation(parser.get(e.reg), sp, psp, e.slot))
      return UNW_EBADFRAME;

  // The preserved floating-point registers, in the 16-byte spill format:
  // the significand, and then the sign and the exponent (as getf.exp gives
  // them).
  for (unsigned i = 0; i < 20; ++i) {
    Reg r = Reg(kRegF2 + i);
    if (!effective(r))
      continue;
    const RegInfo &ri = parser.get(r);
    uint64_t addr;
    if (ri.where == kWhereSPRel)
      addr = sp + static_cast<uint64_t>(ri.val);
    else if (ri.where == kWherePSPRel)
      addr = psp + static_cast<uint64_t>(ri.val);
    else
      return UNW_EBADFRAME;
    caller.__f[2 * i] = load(addr + 8) & 0x3ffff;
    caller.__f[2 * i + 1] = load(addr);
  }

  // The frame of the caller ends where the frame of this procedure starts.
  caller.__bspend = _registers.getBSP();
  caller.__pfs = pfs;
  caller.__ip = rp;
  caller.__sp = psp;
  s = caller;

  if (rp == 0)
    return UNW_STEP_END;
  setInfoBasedOnIPRegister(true);
  return UNW_STEP_SUCCESS;
}

template <typename A> void UnwindCursor<A, Registers_ia64>::jumpto() {
  _registers.jumpto();
}

} // namespace libunwind

#endif // _LIBUNWIND_SUPPORT_IA64_UNWIND

#endif // __UNWINDCURSOR_IA64_HPP__
