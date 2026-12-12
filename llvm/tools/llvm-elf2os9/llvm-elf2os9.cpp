//===- llvm-elf2os9.cpp - Convert an m68k ELF program to an OS-9 module ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Turns an m68k ELF executable, linked with --emit-relocs and os9.ld, into an
// OS-9/68K program module, which CD-RTOS (the OS-9 of the Philips CD-i) and
// OS-9/68K load with F$Load and start with F$Fork.
//
// The program has two address spaces. The module (the header, the code and
// the constants) is linked at --module-base, with room for the header before
// the code. The data area of the process is linked at address 0. At run time
// the module is anywhere in memory, and the kernel allocates a data area for
// each process, copies the initialized data into it and points A6 32K past
// its start. The code is PC-relative and reaches the data through A6, so only
// the addresses in the data area change from process to process: each
// 32-bit absolute relocation in the data area becomes an entry in one of the
// two "initialized references" tables, which the kernel adds the module or
// the data area address to.
//
// The module is: the header (0x48 bytes), the code and constants, the
// initialized data, the references tables, the module name, and the CRC.
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/SmallVector.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Object/ELFObjectFile.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/WithColor.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <map>

using namespace llvm;
using namespace llvm::object;

static cl::OptionCategory Cat("llvm-elf2os9 options");
static cl::opt<std::string> InputFile(cl::Positional, cl::Required,
                                      cl::desc("<input ELF>"), cl::cat(Cat));
static cl::opt<std::string> OutputFile("o", cl::Required,
                                       cl::desc("Output module file"),
                                       cl::value_desc("file"), cl::cat(Cat));
static cl::opt<std::string>
    ModuleName("name", cl::desc("Module name (default: the output file name)"),
               cl::value_desc("name"), cl::cat(Cat));
static cl::opt<std::string>
    StackSize("stack",
              cl::desc("Stack size in bytes (default: the value of the "
                       "symbol __os9_stack_size, or else 8192)"),
              cl::value_desc("bytes"), cl::cat(Cat));
static cl::opt<std::string>
    Edition("edition",
            cl::desc("Module edition (default: the value of the symbol "
                     "__os9_edition, or else 1)"),
            cl::value_desc("n"), cl::cat(Cat));
static cl::opt<unsigned> Revision("revision",
                                  cl::desc("Module revision level, 0 to 15"),
                                  cl::init(0), cl::cat(Cat));
static cl::opt<uint64_t>
    ModuleBase("module-base",
               cl::desc("Address the module is linked at (default: "
                        "0x10000000, as in os9.ld)"),
               cl::init(0x10000000), cl::cat(Cat));
static cl::opt<bool> Verbose("v", cl::desc("Print the module layout"),
                             cl::cat(Cat));

static StringRef ToolName;

/// Prints an error message and exits.
[[noreturn]] static void fail(const Twine &Msg) {
  WithColor::error(errs(), ToolName) << Msg << "\n";
  exit(1);
}

using ELFT = ELF32BE;
using Elf_Shdr = ELFT::Shdr;
using Elf_Sym = ELFT::Sym;

/// Size of a program module header, which the code follows.
static constexpr uint32_t HeaderSize = 0x48;

/// Appends a big-endian 16-bit value.
static void put16(std::string &Out, uint16_t V) {
  char B[2];
  support::endian::write16be(B, V);
  Out.append(B, 2);
}

/// Appends a big-endian 32-bit value.
static void put32(std::string &Out, uint32_t V) {
  char B[4];
  support::endian::write32be(B, V);
  Out.append(B, 4);
}

/// Writes a big-endian 16-bit value at offset Off.
static void set16(std::string &Out, size_t Off, uint16_t V) {
  support::endian::write16be(&Out[Off], V);
}

/// Writes a big-endian 32-bit value at offset Off.
static void set32(std::string &Out, size_t Off, uint32_t V) {
  support::endian::write32be(&Out[Off], V);
}

/// Updates the OS-9 module CRC (CRC-24 with the polynomial 0x800063, most
/// significant bit first) with the bytes in Data.
static uint32_t crc24(uint32_t Crc, StringRef Data) {
  for (unsigned char C : Data) {
    Crc ^= uint32_t(C) << 16;
    for (int I = 0; I < 8; ++I) {
      Crc <<= 1;
      if (Crc & 0x1000000)
        Crc ^= 0x800063;
    }
    Crc &= 0xFFFFFF;
  }
  return Crc;
}

/// Parses a number option, or returns Default if it is empty.
static uint32_t parseNumber(StringRef Name, StringRef S, uint32_t Default) {
  if (S.empty())
    return Default;
  uint32_t V;
  if (S.getAsInteger(0, V))
    fail("invalid value '" + S + "' for --" + Name);
  return V;
}

/// Converts the ELF program to an OS-9 program module.
int main(int argc, char **argv) {
  InitLLVM X(argc, argv);
  ToolName = argv[0];
  cl::HideUnrelatedOptions(Cat);
  cl::ParseCommandLineOptions(
      argc, argv, "Convert an m68k ELF program to an OS-9 program module\n");
  if (Revision > 15)
    fail("--revision must be 0 to 15");

  auto BufOrErr = MemoryBuffer::getFile(InputFile);
  if (!BufOrErr)
    fail(InputFile + ": " + BufOrErr.getError().message());
  auto ObjOrErr = ELFFile<ELFT>::create((*BufOrErr)->getBuffer());
  if (!ObjOrErr)
    fail(InputFile + ": " + toString(ObjOrErr.takeError()));
  const ELFFile<ELFT> &Obj = *ObjOrErr;
  const auto &Hdr = Obj.getHeader();
  if (Hdr.e_machine != ELF::EM_68K)
    fail(InputFile + ": not an m68k ELF file");
  if (Hdr.e_type != ELF::ET_EXEC)
    fail(InputFile + ": not an executable; link it first (with --emit-relocs)");

  auto SecsOrErr = Obj.sections();
  if (!SecsOrErr)
    fail(toString(SecsOrErr.takeError()));
  auto Secs = *SecsOrErr;

  // Symbols that set defaults: __os9_stack_size and __os9_edition.
  std::map<std::string, uint64_t> Defaults;
  for (const Elf_Shdr &S : Secs) {
    if (S.sh_type != ELF::SHT_SYMTAB)
      continue;
    auto Syms = Obj.symbols(&S);
    auto StrTab = Obj.getStringTableForSymtab(S);
    if (!Syms || !StrTab)
      continue;
    for (const Elf_Sym &Sym : *Syms) {
      auto Name = Sym.getName(*StrTab);
      if (Name && (*Name == "__os9_stack_size" || *Name == "__os9_edition") &&
          Sym.st_shndx != ELF::SHN_UNDEF)
        Defaults[Name->str()] = Sym.st_value;
    }
  }
  uint32_t Stack = parseNumber(
      "stack", StackSize,
      Defaults.count("__os9_stack_size") ? Defaults["__os9_stack_size"] : 8192);
  uint32_t Ed = parseNumber(
      "edition", Edition,
      Defaults.count("__os9_edition") ? Defaults["__os9_edition"] : 1);
  if (Ed > 0xFFFF)
    fail("the edition must fit in 16 bits");

  // Allocated sections: the ones at or above the module base are in the
  // module, the ones below it in the data area.
  uint64_t CodeStart = ModuleBase + HeaderSize;
  uint64_t CodeEnd = CodeStart, DataEnd = 0, IDataEnd = 0;
  auto InModule = [&](const Elf_Shdr &S) { return S.sh_addr >= ModuleBase; };
  for (const Elf_Shdr &S : Secs) {
    if (!(S.sh_flags & ELF::SHF_ALLOC) || S.sh_size == 0)
      continue;
    Expected<StringRef> Name = Obj.getSectionName(S);
    if (!Name)
      fail(toString(Name.takeError()));
    if (S.sh_flags & ELF::SHF_TLS)
      fail("thread-local data isn't supported on OS-9");
    uint64_t End = S.sh_addr + S.sh_size;
    if (InModule(S)) {
      if (S.sh_addr < CodeStart)
        fail("section " + *Name +
             " overlaps the module header; link with os9.ld");
      if (S.sh_type == ELF::SHT_NOBITS)
        fail("section " + *Name + " has no contents but is in the module");
      if (S.sh_flags & ELF::SHF_WRITE)
        fail("writable section " + *Name +
             " is in the module; it must be in the data area");
      CodeEnd = std::max(CodeEnd, End);
    } else {
      DataEnd = std::max(DataEnd, End);
      if (S.sh_type != ELF::SHT_NOBITS)
        IDataEnd = std::max(IDataEnd, End);
    }
  }
  if (CodeEnd == CodeStart)
    fail(InputFile + ": no code");
  if (CodeEnd - ModuleBase > 0x7FFFFFFF)
    fail("the module is too large");
  if (Hdr.e_entry < CodeStart || Hdr.e_entry >= CodeEnd)
    fail("the entry point is not in the code");

  // The module image, header included, and the initialized data.
  std::string Mod(CodeEnd - ModuleBase, '\0');
  std::string IData(IDataEnd, '\0');
  for (const Elf_Shdr &S : Secs) {
    if (!(S.sh_flags & ELF::SHF_ALLOC) || S.sh_size == 0 ||
        S.sh_type == ELF::SHT_NOBITS)
      continue;
    auto Contents = Obj.getSectionContents(S);
    if (!Contents)
      fail(toString(Contents.takeError()));
    if (InModule(S))
      llvm::copy(*Contents, Mod.begin() + (S.sh_addr - ModuleBase));
    else
      llvm::copy(*Contents, IData.begin() + S.sh_addr);
  }

  // The section of each section index, and if it is in the module.
  auto InImage = [&](unsigned Shndx) {
    return Shndx != ELF::SHN_UNDEF && Shndx != ELF::SHN_ABS &&
           Shndx < ELF::SHN_LORESERVE && Shndx < Secs.size() &&
           (Secs[Shndx].sh_flags & ELF::SHF_ALLOC);
  };

  // Check the relocations, and collect the addresses in the data area that
  // the kernel relocates.
  std::vector<uint32_t> CodeRefs, DataRefs;
  bool SawRelocs = false;
  for (const Elf_Shdr &RS : Secs) {
    if (RS.sh_type == ELF::SHT_REL)
      fail("SHT_REL relocations aren't supported");
    if (RS.sh_type != ELF::SHT_RELA || RS.sh_info >= Secs.size())
      continue;
    const Elf_Shdr &Target = Secs[RS.sh_info];
    if (!(Target.sh_flags & ELF::SHF_ALLOC))
      continue; // Relocations for a non-allocated section, such as debug info.
    SawRelocs = true;
    bool FromModule = InModule(Target);
    Expected<StringRef> TargetName = Obj.getSectionName(Target);
    if (!TargetName)
      fail(toString(TargetName.takeError()));
    auto SymTab = Obj.getSection(RS.sh_link);
    if (!SymTab)
      fail(toString(SymTab.takeError()));
    auto StrTab = Obj.getStringTableForSymtab(**SymTab);
    if (!StrTab)
      fail(toString(StrTab.takeError()));
    auto Relas = Obj.relas(RS);
    if (!Relas)
      fail(toString(Relas.takeError()));
    for (const auto &R : *Relas) {
      uint32_t Type = R.getType(false);
      if (Type == ELF::R_68K_NONE)
        continue;
      if (R.r_offset < Target.sh_addr ||
          R.r_offset >= Target.sh_addr + Target.sh_size)
        fail("relocation outside its section");
      auto Sym = Obj.getRelocationSymbol(R, *SymTab);
      if (!Sym)
        fail(toString(Sym.takeError()));
      unsigned Shndx = *Sym ? (*Sym)->st_shndx : ELF::SHN_UNDEF;
      // The code reaches data as an offset from A6. For an undefined weak
      // variable, that address is the data area, not NULL, so a test of
      // the address would be wrong.
      if (*Sym && Shndx == ELF::SHN_UNDEF &&
          (*Sym)->getBinding() == ELF::STB_WEAK && FromModule &&
          Type == ELF::R_68K_16) {
        std::string Name = "?";
        if (auto N = (*Sym)->getName(*StrTab))
          Name = N->str();
        fail("the code uses the undefined weak variable " + Name +
             "; OS-9 code reaches data relative to A6, so its address is "
             "not NULL. Give it a weak definition");
      }
      // A section symbol of a section the linker dropped is index 0, as is
      // an undefined weak symbol: the value is final.
      if (!InImage(Shndx))
        continue;
      bool ToModule = InModule(Secs[Shndx]);
      std::string SymName = "?";
      if (*Sym) {
        if ((*Sym)->getType() == ELF::STT_SECTION) {
          if (auto N = Obj.getSectionName(Secs[Shndx]))
            SymName = N->str();
        } else if (auto N = (*Sym)->getName(*StrTab)) {
          SymName = N->str();
        }
      }
      auto Where = [&]() {
        return "in " + TargetName->str() + " at 0x" + utohexstr(R.r_offset) +
               " to " + SymName;
      };
      int64_t Value = int64_t((*Sym)->st_value) + R.r_addend;

      switch (Type) {
      case ELF::R_68K_32: {
        if (FromModule) {
          // In the code, a 32-bit offset into the data area is a constant.
          // The address of something in the module can't be: the module
          // can be anywhere and is shared by every process.
          if (ToModule)
            fail("absolute address " + Where() +
                 " in the module; OS-9 code must be position-independent "
                 "(compile for m68k-cdi or m68k-os9)");
          break;
        }
        if (Target.sh_type == ELF::SHT_NOBITS)
          fail("relocation in the bss " + Where());
        uint64_t Off = R.r_offset;
        if (Off % 2)
          fail("address at an odd offset " + Where() +
               "; the 68000 can't relocate it");
        if (Off + 4 > IData.size())
          fail("relocation outside the initialized data " + Where());
        if (ToModule) {
          // The kernel adds the address of the module.
          uint32_t V = support::endian::read32be(&IData[Off]);
          support::endian::write32be(&IData[Off], uint32_t(V - ModuleBase));
          CodeRefs.push_back(Off);
        } else {
          // The kernel adds the address of the data area.
          DataRefs.push_back(Off);
        }
        break;
      }
      case ELF::R_68K_16:
      case ELF::R_68K_8:
        if (!FromModule)
          fail("16- or 8-bit address " + Where() +
               " in the data area; the kernel relocates only 32-bit "
               "addresses");
        if (ToModule)
          fail("16- or 8-bit absolute address " + Where() +
               "; OS-9 code must be position-independent");
        // An offset from A6, which points 32K into the data area.
        if (Type == ELF::R_68K_16 && (Value < -32768 || Value > 32767))
          fail("data offset " + Where() +
               " is out of range: the data area of an OS-9 program can be "
               "at most 64K");
        break;
      case ELF::R_68K_PC32:
      case ELF::R_68K_PC16:
      case ELF::R_68K_PC8:
      case ELF::R_68K_PLT32:
      case ELF::R_68K_PLT16:
      case ELF::R_68K_PLT8:
        // The module and the data area move apart, so a PC-relative
        // reference must stay in its own part.
        if (FromModule != ToModule)
          fail("PC-relative reference " + Where() + " from the " +
               (FromModule ? "module to the data area"
                           : "data area to the module") +
               "; compile for m68k-cdi or m68k-os9");
        break;
      default:
        fail("unsupported relocation type " + Twine(Type) + " " + Where());
      }
    }
  }
  if (!SawRelocs)
    WithColor::warning(errs(), ToolName)
        << "no relocations found; was the program linked with --emit-relocs?\n";

  // The references tables: groups of offsets with the same high word, each
  // a high word, a count and the low words, then a long 0.
  auto WriteRefs = [](std::string &Out, std::vector<uint32_t> &Refs) {
    llvm::sort(Refs);
    Refs.erase(std::unique(Refs.begin(), Refs.end()), Refs.end());
    for (size_t I = 1; I < Refs.size(); ++I)
      if (Refs[I] - Refs[I - 1] < 4)
        fail("overlapping addresses at data offset " + Twine(Refs[I]));
    size_t I = 0;
    while (I < Refs.size()) {
      uint16_t High = Refs[I] >> 16;
      size_t J = I;
      while (J < Refs.size() && Refs[J] >> 16 == High && J - I < 0xFFFF)
        ++J;
      put16(Out, High);
      put16(Out, J - I);
      for (; I < J; ++I)
        put16(Out, Refs[I] & 0xFFFF);
    }
    put32(Out, 0);
  };

  // The initialized data: the offset to copy it to, the byte count, the
  // bytes.
  uint32_t IDataOff = Mod.size();
  put32(Mod, 0);
  put32(Mod, IData.size());
  Mod += IData;
  if (Mod.size() % 2)
    Mod += '\0';
  uint32_t IRefsOff = Mod.size();
  size_t NumCodeRefs = CodeRefs.size(), NumDataRefs = DataRefs.size();
  WriteRefs(Mod, CodeRefs);
  WriteRefs(Mod, DataRefs);

  std::string Name = ModuleName.empty() ? sys::path::filename(OutputFile).str()
                                        : std::string(ModuleName);
  if (Name.empty() || Name.find('\0') != std::string::npos)
    fail("invalid module name");
  uint32_t NameOff = Mod.size();
  Mod += Name;
  Mod += '\0';
  if (Mod.size() % 2)
    Mod += '\0';
  // A zero byte, then the 3-byte CRC: the module size is even.
  Mod += '\0';
  uint32_t Size = Mod.size() + 3;

  // The data area: the variables, rounded up to a long.
  uint32_t Mem = (DataEnd + 3) & ~3u;

  // The header.
  set16(Mod, 0x00, 0x4AFC);                   // M$ID: sync bytes
  set16(Mod, 0x02, 1);                        // M$SysRev: module format
  set32(Mod, 0x04, Size);                     // M$Size
  set32(Mod, 0x08, 0);                        // M$Owner: super user
  set32(Mod, 0x0C, NameOff);                  // M$Name
  set16(Mod, 0x10, 0x0555);                   // M$Accs: read and execute
  set16(Mod, 0x12, 0x0101);                   // M$Type Prgm, M$Lang Objct
  set16(Mod, 0x14, 0x8000 | Revision);        // M$Attr re-entrant, M$Revs
  set16(Mod, 0x16, Ed);                       // M$Edit
  set32(Mod, 0x18, 0);                        // M$Usage
  set32(Mod, 0x1C, 0);                        // M$Symbol
  set32(Mod, 0x30, Hdr.e_entry - ModuleBase); // M$Exec
  set32(Mod, 0x34, 0);                        // M$Excpt
  set32(Mod, 0x38, Mem);                      // M$Mem
  set32(Mod, 0x3C, Stack);                    // M$Stack
  set32(Mod, 0x40, IDataOff);                 // M$IData
  set32(Mod, 0x44, IRefsOff);                 // M$IRefs
  // M$Parity: the one's complement of the exclusive OR of the header words
  // before it.
  uint16_t Parity = 0;
  for (size_t Off = 0; Off < 0x2E; Off += 2)
    Parity ^= support::endian::read16be(&Mod[Off]);
  set16(Mod, 0x2E, ~Parity);

  // The CRC of all the bytes before it, complemented.
  uint32_t Crc = ~crc24(0xFFFFFF, Mod) & 0xFFFFFF;
  Mod += char(Crc >> 16);
  Mod += char(Crc >> 8);
  Mod += char(Crc);

  if (Verbose)
    outs() << "module '" << Name << "': " << Size << " bytes, code "
           << (CodeEnd - CodeStart) << ", data " << Mem << " (" << IData.size()
           << " initialized), stack " << Stack << ", " << NumCodeRefs
           << " code and " << NumDataRefs << " data references\n";

  auto BufOut = FileOutputBuffer::create(OutputFile, Mod.size(),
                                         FileOutputBuffer::F_executable);
  if (!BufOut)
    fail(OutputFile + ": " + toString(BufOut.takeError()));
  llvm::copy(Mod, (*BufOut)->getBufferStart());
  if (Error E = (*BufOut)->commit())
    fail(OutputFile + ": " + toString(std::move(E)));
  return 0;
}
