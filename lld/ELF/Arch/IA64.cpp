//===- IA64.cpp -----------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// IA-64 (Itanium) static executables.
//
// - Code is a sequence of 16-byte bundles. The offset of an instruction
//   relocation is bundle + slot, and the relocation changes fields of that
//   slot (llvm/BinaryFormat/IA64.h has the encoders). A branch displacement
//   counts from the bundle.
// - The global pointer (gp, the __gp symbol) is the start of .got. An
//   @ltoff relocation gives the gp-relative offset of a linkage table entry
//   with the value of the symbol plus the addend; @gprel gives the
//   gp-relative offset of the symbol. The linkage table entries and the
//   generic GOT entries (TLS) are both in .got.
// - A function pointer is the address of an official function descriptor:
//   the entry address and the gp of the function, 16 bytes in .opd. The
//   linker makes one descriptor for each function that an @fptr
//   relocation names.
// - @segrel values are relative to the start of the segment of the section
//   that has the relocation. The unwind table uses them.
// - The data segment is in region 3 (0x6000000000000000), the text segment
//   in region 2, as GNU ld does.
//
// Shared objects, PIE and dynamic linking are not supported yet.
//
//===----------------------------------------------------------------------===//

#include "llvm/BinaryFormat/IA64.h"
#include "InputFiles.h"
#include "OutputSections.h"
#include "RelocScan.h"
#include "Symbols.h"
#include "SyntheticSections.h"
#include "Target.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/Support/Endian.h"

using namespace llvm;
using namespace llvm::object;
using namespace llvm::support::endian;
using namespace llvm::ELF;
using namespace lld;
using namespace lld::elf;

namespace {
/// True for the relocations whose value is the address of the function
/// descriptor of the symbol.
bool isFptrReloc(RelType type) {
  switch (type) {
  case R_IA64_FPTR64I:
  case R_IA64_FPTR32LSB:
  case R_IA64_FPTR64LSB:
  case R_IA64_LTOFF_FPTR22:
  case R_IA64_LTOFF_FPTR64I:
  case R_IA64_LTOFF_FPTR32LSB:
  case R_IA64_LTOFF_FPTR64LSB:
    return true;
  default:
    return false;
  }
}

/// True for the @fptr relocations that use a GOT entry with the address of
/// the descriptor (@ltoff(@fptr(sym))).
bool isLtoffFptrReloc(RelType type) {
  return isFptrReloc(type) && type != R_IA64_FPTR64I &&
         type != R_IA64_FPTR32LSB && type != R_IA64_FPTR64LSB;
}

/// A synthetic section that is a table of fixed-size entries. Each entry is
/// for one key and has a local symbol at its start. The entries are made in
/// a serial pass before the parallel scan, so their order does not depend on
/// the threads.
template <class Key> class EntryTableSection : public SyntheticSection {
public:
  /// Make an empty table of \p entrySize-byte entries.
  EntryTableSection(Ctx &ctx, StringRef name, uint32_t flags,
                    uint32_t entrySize)
      : SyntheticSection(ctx, name, SHT_PROGBITS, flags, 8),
        entrySize(entrySize) {}

  /// Get the entry symbol of \p key. Make the entry if there is none, with
  /// the name "<kind>(<name of sym>)" for the diagnostics.
  Defined *getEntry(const Key &key, const Symbol &sym, StringRef kind) {
    auto [it, inserted] = entries.try_emplace(key, nullptr);
    if (inserted)
      it->second = makeDefined(
          ctx.internalFile, ctx.saver.save(kind + "(" + sym.getName() + ")"),
          STB_LOCAL, STV_DEFAULT, STT_OBJECT, entrySize * (entries.size() - 1),
          entrySize, this);
    return it->second;
  }

  /// Get the entry symbol of \p key, or null. Safe while threads scan.
  Defined *findEntry(const Key &key) const { return entries.lookup(key); }

  /// The size of all the entries.
  size_t getSize() const override { return entrySize * entries.size(); }
  /// No entry: no section.
  bool isNeeded() const override { return !entries.empty(); }

protected:
  /// The entries, in the order of their first relocation.
  MapVector<Key, Defined *> entries;
  /// The size of one entry in bytes.
  uint32_t entrySize;
};

/// The official function descriptors (.opd). Each one has the entry address
/// of a function and the gp.
class OpdSection final : public EntryTableSection<Symbol *> {
public:
  /// Make an empty .opd.
  OpdSection(Ctx &ctx) : EntryTableSection(ctx, ".opd", SHF_ALLOC, 16) {}

  /// Write each descriptor: the entry address, then the gp.
  void writeTo(uint8_t *buf) override {
    uint64_t gp = ctx.in.got->getVA();
    for (auto [fn, desc] : entries) {
      write64le(buf + desc->value, fn->getVA(ctx));
      write64le(buf + desc->value + 8, gp);
    }
  }
};

/// The linkage table entries of the @ltoff relocations. Each entry has the
/// value of a symbol plus an addend. The generic GOT cannot hold them: it
/// has one entry for each symbol and adds the addend to the address of the
/// entry, but @ltoff(sym + addend) needs an entry with the value sym +
/// addend. The compiler uses a section symbol and an addend for constants in
/// .rodata.cst*. The section is also called .got, so these entries go in the
/// output section .got, near gp.
class LtoffSection final
    : public EntryTableSection<std::pair<Symbol *, int64_t>> {
public:
  /// Make an empty table.
  LtoffSection(Ctx &ctx)
      : EntryTableSection(ctx, ".got", SHF_ALLOC | SHF_WRITE, 8) {}

  /// Write the value of each symbol plus its addend.
  void writeTo(uint8_t *buf) override {
    for (auto [key, entry] : entries)
      write64le(buf + entry->value, key.first->getVA(ctx, key.second));
  }
};

class IA64Target final : public TargetInfo {
public:
  /// Set the relocation types, the page sizes and the image base.
  IA64Target(Ctx &);
  /// Get the ELF header flags: LP64 and the flags of the first object.
  uint32_t calcEFlags() const override;
  /// Make .opd and the @ltoff entries before the parallel scan.
  void initTargetSpecificSections() override;
  /// Get the expression of a relocation in a section without SHF_ALLOC.
  RelExpr getRelExpr(RelType type, const Symbol &s,
                     const uint8_t *loc) const override;
  /// There are no dynamic relocations yet.
  RelType getDynRel(RelType type) const override;
  /// Scan the relocations of an allocated section.
  void scanSectionImpl(InputSectionBase &sec, ArrayRef<ELF64LE::Rela> rels,
                       unsigned shard);
  /// Scan the relocations of an allocated section (RELA only).
  void scanSection(InputSectionBase &sec, unsigned shard) override {
    elf::scanSection1(*this, sec, shard);
  }
  /// Keep the generic GOT, the base of gp, when there are @ltoff entries.
  void finalizeRelocScan() override;
  /// Write the value of a relocation into its field.
  void relocate(uint8_t *loc, const Relocation &rel,
                uint64_t val) const override;

private:
  /// Add the entries of the @fptr and @ltoff relocations of \p sec.
  void addEntries(InputSectionBase &sec);

  std::unique_ptr<OpdSection> opd;
  std::unique_ptr<LtoffSection> ltoff;
};
} // namespace

IA64Target::IA64Target(Ctx &ctx) : TargetInfo(ctx) {
  symbolicRel = R_IA64_DIR64LSB;
  relativeRel = R_IA64_REL64LSB;
  tlsModuleIndexRel = R_IA64_DTPMOD64LSB;
  tlsOffsetRel = R_IA64_DTPREL64LSB;
  tlsGotRel = R_IA64_TPREL64LSB;
  gotHeaderEntriesNum = 0;
  usesGotPlt = false;

  // Linux uses 16 KiB pages; GNU ld aligns the segments to 64 KiB.
  defaultCommonPageSize = 0x4000;
  defaultMaxPageSize = 0x10000;
  // Region 2: the text segment of an executable.
  defaultImageBase = 0x4000000000000000;
}

uint32_t IA64Target::calcEFlags() const {
  // All objects are LP64. Keep the flags of the first object (the
  // architecture version and the OS bits).
  uint32_t flags = EF_IA_64_ABI64;
  for (InputFile *f : ctx.objectFiles) {
    flags |= cast<ObjFile<ELF64LE>>(f)->getObj().getHeader().e_flags;
    break;
  }
  return flags;
}

void IA64Target::initTargetSpecificSections() {
  opd = std::make_unique<OpdSection>(ctx);
  ctx.inputSections.push_back(opd.get());
  ltoff = std::make_unique<LtoffSection>(ctx);
  ctx.inputSections.push_back(ltoff.get());

  for (InputSectionBase *sec : ctx.inputSections)
    if (sec->isLive() && (sec->flags & SHF_ALLOC) && sec->file &&
        !isa<SyntheticSection>(sec))
      addEntries(*sec);
}

void IA64Target::finalizeRelocScan() {
  // gp is the start of the generic GOT, so it must stay.
  if (ltoff->isNeeded())
    ctx.in.got->hasGotOffRel.store(true, std::memory_order_relaxed);
}

void IA64Target::addEntries(InputSectionBase &sec) {
  SmallVector<ELF64LE::Rela, 0> storage;
  for (const ELF64LE::Rela &rel : sec.relas(storage)) {
    RelType type = rel.getType(false);
    Symbol &sym = sec.file->getSymbol(rel.getSymbol(false));
    switch (type) {
    case R_IA64_LTOFF22:
    case R_IA64_LTOFF22X:
    case R_IA64_LTOFF64I:
      ltoff->getEntry({&sym, rel.r_addend}, sym, "@ltoff");
      break;
    default:
      if (!isFptrReloc(type))
        break;
      // An undefined weak function has no descriptor: its pointer is 0,
      // and the @ltoff entry of the symbol holds 0.
      Symbol *target = &sym;
      if (sym.isDefined())
        target = opd->getEntry(&sym, sym, "@fptr");
      if (isLtoffFptrReloc(type))
        ltoff->getEntry({target, 0}, *target, "@ltoff");
      break;
    }
  }
}

RelExpr IA64Target::getRelExpr(RelType type, const Symbol &s,
                               const uint8_t *loc) const {
  // Only for the relocations of the sections without SHF_ALLOC (debug
  // information).
  switch (type) {
  case R_IA64_NONE:
    return R_NONE;
  case R_IA64_DIR32LSB:
  case R_IA64_DIR64LSB:
    return R_ABS;
  case R_IA64_PCREL32LSB:
  case R_IA64_PCREL64LSB:
    return R_PC;
  case R_IA64_DTPREL32LSB:
  case R_IA64_DTPREL64LSB:
    return R_DTPREL;
  case R_IA64_SECREL32LSB:
  case R_IA64_SECREL64LSB:
    return RE_IA64_SECREL;
  default:
    Err(ctx) << getErrorLoc(ctx, loc) << "unknown relocation (" << type.v
             << ") against symbol " << &s;
    return R_NONE;
  }
}

RelType IA64Target::getDynRel(RelType type) const {
  // There is no dynamic linking yet.
  return R_IA64_NONE;
}

void IA64Target::scanSectionImpl(InputSectionBase &sec,
                                 ArrayRef<ELF64LE::Rela> rels, unsigned shard) {
  RelocScan rs(ctx, &sec, shard);
  sec.relocations.reserve(rels.size());
  for (const ELF64LE::Rela &rel : rels) {
    uint32_t symIdx = rel.getSymbol(false);
    Symbol &sym = sec.file->getSymbol(symIdx);
    uint64_t offset = rel.r_offset;
    RelType type = rel.getType(false);
    if (sym.isUndefined() && symIdx != 0 &&
        rs.maybeReportUndefined(cast<Undefined>(sym), offset))
      continue;
    int64_t addend = rel.r_addend;
    RelExpr expr;
    switch (type) {
    case R_IA64_NONE:
    case R_IA64_LDXMOV:
      continue;

    // Absolute values.
    case R_IA64_IMM14:
    case R_IA64_IMM22:
    case R_IA64_IMM64:
    case R_IA64_DIR32LSB:
    case R_IA64_DIR64LSB:
      expr = R_ABS;
      break;

    // Branches.
    case R_IA64_PCREL21B:
    case R_IA64_PCREL21BI:
    case R_IA64_PCREL21M:
    case R_IA64_PCREL21F:
    case R_IA64_PCREL60B:
      rs.processR_PLT_PC(type, offset, addend, sym);
      continue;

    // Other PC-relative values.
    case R_IA64_PCREL22:
    case R_IA64_PCREL64I:
    case R_IA64_PCREL32LSB:
    case R_IA64_PCREL64LSB:
      rs.processR_PC(type, offset, addend, sym);
      continue;

    // gp-relative values. gp is the start of .got, so .got must stay.
    case R_IA64_GPREL22:
    case R_IA64_GPREL64I:
    case R_IA64_GPREL32LSB:
    case R_IA64_GPREL64LSB:
      ctx.in.got->hasGotOffRel.store(true, std::memory_order_relaxed);
      sec.addReloc({R_GOTREL, type, offset, addend, &sym});
      continue;

    // The gp-relative offset of a GOT entry with the address of the symbol.
    case R_IA64_LTOFF22:
    case R_IA64_LTOFF22X:
    case R_IA64_LTOFF64I:
      sec.addReloc(
          {R_GOTREL, type, offset, 0, ltoff->findEntry({&sym, addend})});
      continue;

    // Function descriptors.
    case R_IA64_FPTR64I:
    case R_IA64_FPTR32LSB:
    case R_IA64_FPTR64LSB:
    case R_IA64_LTOFF_FPTR22:
    case R_IA64_LTOFF_FPTR64I:
    case R_IA64_LTOFF_FPTR32LSB:
    case R_IA64_LTOFF_FPTR64LSB: {
      // The descriptor, or the symbol for an undefined weak function.
      Symbol *target = &sym;
      if (Defined *desc = opd->findEntry(&sym))
        target = desc;
      if (isLtoffFptrReloc(type))
        sec.addReloc(
            {R_GOTREL, type, offset, 0, ltoff->findEntry({target, 0})});
      else
        sec.addReloc({R_ABS, type, offset, addend, target});
      continue;
    }

    // Offsets from the start of the segment or of the output section.
    case R_IA64_SEGREL32LSB:
    case R_IA64_SEGREL64LSB:
      sec.addReloc({RE_IA64_SEGREL, type, offset, addend, &sym});
      continue;
    case R_IA64_SECREL32LSB:
    case R_IA64_SECREL64LSB:
      sec.addReloc({RE_IA64_SECREL, type, offset, addend, &sym});
      continue;

    // TLS, Local Exec.
    case R_IA64_TPREL14:
    case R_IA64_TPREL22:
    case R_IA64_TPREL64I:
    case R_IA64_TPREL64LSB:
      if (rs.checkTlsLe(offset, sym, type))
        continue;
      expr = R_TPREL;
      break;
    // TLS, Initial Exec. The code loads the GOT entry, so the linker does
    // not change it to Local Exec.
    case R_IA64_LTOFF_TPREL22:
      rs.handleTlsIe<false>(R_GOT_OFF, type, offset, addend, sym);
      continue;
    // TLS, General Dynamic: a pair of GOT entries (module, offset).
    case R_IA64_LTOFF_DTPMOD22:
      sym.setFlags(NEEDS_TLSGD);
      sec.addReloc({R_TLSGD_GOT, type, offset, addend, &sym});
      continue;
    case R_IA64_LTOFF_DTPREL22:
      sym.setFlags(NEEDS_TLSGD);
      sec.addReloc({R_TLSGD_GOT, type, offset, addend + 8, &sym});
      continue;
    case R_IA64_DTPREL14:
    case R_IA64_DTPREL22:
    case R_IA64_DTPREL64I:
    case R_IA64_DTPREL32LSB:
    case R_IA64_DTPREL64LSB:
      expr = R_DTPREL;
      break;

    default:
      Err(ctx) << getErrorLoc(ctx, sec.content().data() + offset)
               << "unknown relocation (" << type.v << ") against symbol "
               << &sym;
      continue;
    }
    rs.process(expr, type, offset, sym, addend);
  }
}

void IA64Target::relocate(uint8_t *loc, const Relocation &rel,
                          uint64_t val) const {
  // The slot of an instruction relocation is in the low bits of its offset.
  unsigned slot = rel.offset & 0xf;
  uint8_t *bundle = loc - slot;
  int64_t sval = int64_t(val);
  switch (rel.type) {
  case R_IA64_IMM14:
  case R_IA64_TPREL14:
  case R_IA64_DTPREL14:
    checkInt(ctx, loc, sval, 14, rel);
    llvm::IA64::orSlot(bundle, slot, llvm::IA64::encodeImm14(sval));
    break;
  case R_IA64_PCREL22:
    // From the bundle, as the other instruction relocations.
    val += slot;
    sval = int64_t(val);
    [[fallthrough]];
  case R_IA64_IMM22:
  case R_IA64_GPREL22:
  case R_IA64_LTOFF22:
  case R_IA64_LTOFF22X:
  case R_IA64_LTOFF_FPTR22:
  case R_IA64_TPREL22:
  case R_IA64_DTPREL22:
  case R_IA64_LTOFF_TPREL22:
  case R_IA64_LTOFF_DTPMOD22:
  case R_IA64_LTOFF_DTPREL22:
    checkInt(ctx, loc, sval, 22, rel);
    llvm::IA64::orSlot(bundle, slot, llvm::IA64::encodeImm22(sval));
    break;
  case R_IA64_IMM64:
  case R_IA64_GPREL64I:
  case R_IA64_LTOFF64I:
  case R_IA64_PCREL64I:
  case R_IA64_FPTR64I:
  case R_IA64_LTOFF_FPTR64I:
  case R_IA64_TPREL64I:
  case R_IA64_DTPREL64I:
    // movl: the L part is in slot 1 and the X part in slot 2.
    if (rel.type == R_IA64_PCREL64I)
      val += slot;
    llvm::IA64::orSlot(bundle, 1, llvm::IA64::encodeImm64L(val));
    llvm::IA64::orSlot(bundle, 2, llvm::IA64::encodeImm64X(val));
    break;
  case R_IA64_PCREL21B:
  case R_IA64_PCREL21BI:
  case R_IA64_PCREL21M:
  case R_IA64_PCREL21F:
  case R_IA64_PCREL60B: {
    // The displacement is from the bundle, in bundles.
    int64_t disp = sval + slot;
    checkAlignment(ctx, loc, disp, 16, rel);
    if (rel.type == R_IA64_PCREL60B) {
      llvm::IA64::orSlot(bundle, 1, llvm::IA64::encodeTarget60L(disp >> 4));
      llvm::IA64::orSlot(bundle, 2, llvm::IA64::encodeTarget60X(disp >> 4));
      break;
    }
    checkInt(ctx, loc, disp, 25, rel);
    uint64_t bits =
        rel.type == R_IA64_PCREL21M   ? llvm::IA64::encodeTarget21M(disp >> 4)
        : rel.type == R_IA64_PCREL21F ? llvm::IA64::encodeTarget21F(disp >> 4)
                                      : llvm::IA64::encodeTarget21(disp >> 4);
    llvm::IA64::orSlot(bundle, slot, bits);
    break;
  }
  case R_IA64_DIR32LSB:
    checkIntUInt(ctx, loc, val, 32, rel);
    write32le(loc, val);
    break;
  case R_IA64_FPTR32LSB:
  case R_IA64_SEGREL32LSB:
  case R_IA64_SECREL32LSB:
    checkUInt(ctx, loc, val, 32, rel);
    write32le(loc, val);
    break;
  case R_IA64_GPREL32LSB:
  case R_IA64_PCREL32LSB:
  case R_IA64_LTOFF_FPTR32LSB:
  case R_IA64_DTPREL32LSB:
    checkInt(ctx, loc, sval, 32, rel);
    write32le(loc, val);
    break;
  case R_IA64_DIR64LSB:
  case R_IA64_GPREL64LSB:
  case R_IA64_FPTR64LSB:
  case R_IA64_PCREL64LSB:
  case R_IA64_LTOFF_FPTR64LSB:
  case R_IA64_SEGREL64LSB:
  case R_IA64_SECREL64LSB:
  case R_IA64_TPREL64LSB:
  case R_IA64_DTPMOD64LSB:
  case R_IA64_DTPREL64LSB:
    write64le(loc, val);
    break;
  default:
    llvm_unreachable("unknown relocation");
  }
}

/// Make the IA-64 target of the link.
void elf::setIA64TargetInfo(Ctx &ctx) { ctx.target.reset(new IA64Target(ctx)); }
