//===- llvm-elf2coff.cpp - Convert an i386 ELF program to SVR3 COFF -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Turns a static i386 ELF executable into a demand-paged (ZMAGIC) COFF
// executable of the System V Release 3 kind, as IBM AIX PS/2 (magic
// 0x175) and the other i386 System V Release 3 systems (magic 0x14c) load.
//
// The program keeps the addresses it was linked at, so the layout comes
// from the linker script: the allocated sections that aren't writable are
// the text, the writable ones with contents the data, and those without
// contents at the end the bss. The file has the headers, the text, the
// data and the symbol table one after another, with no padding, and the
// kernel pages each section in from its file offset, so a section's
// address must be its file offset modulo the 4K page: the text has to
// start at an address that is the header size (or more) past a page
// boundary, and the data at one that matches where the text ends in the
// file. A linker script puts it there with ". = 0x400000 + (. & 0xfff)".
//
//===----------------------------------------------------------------------===//

#include "llvm/ADT/SmallVector.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/Object/ELFObjectFile.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/WithColor.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>

using namespace llvm;
using namespace llvm::object;

static cl::OptionCategory Cat("llvm-elf2coff options");
static cl::opt<std::string> InputFile(cl::Positional, cl::Required,
                                      cl::desc("<input ELF>"), cl::cat(Cat));
static cl::opt<std::string> OutputFile("o", cl::Required,
                                       cl::desc("Output COFF file"),
                                       cl::value_desc("file"), cl::cat(Cat));
static cl::opt<std::string>
    Magic("magic",
          cl::desc("The file header magic: aixps2 (0x175, IBM AIX PS/2), "
                   "i386 (0x14c, System V Release 3), or a number"),
          cl::value_desc("magic"), cl::init("i386"), cl::cat(Cat));
static cl::opt<bool> Symbols("symbols", cl::desc("Write a COFF symbol table"),
                             cl::cat(Cat));
static cl::opt<bool> Verbose("v", cl::desc("Print the section sizes"),
                             cl::cat(Cat));

static StringRef ToolName;

[[noreturn]] static void fail(const Twine &Msg) {
  WithColor::error(errs(), ToolName) << Msg << "\n";
  exit(1);
}

using ELFT = ELF32LE;
using Elf_Shdr = ELFT::Shdr;

namespace {
// <filehdr.h>, <aouthdr.h>, <scnhdr.h> and <syms.h> of System V Release 3.
enum : uint16_t {
  F_RELFLG = 0x0001, // no relocation information
  F_EXEC = 0x0002,   // executable
  F_LNNO = 0x0004,   // no line numbers
  F_LSYMS = 0x0008,  // no local symbols
  F_AR32WR = 0x0100, // little-endian 32-bit words
  F_AIXPS2 = 0x0800, // set by AIX PS/2's ld in every program
  ZMAGIC = 0x010b,   // demand-paged executable
};
enum : uint32_t {
  STYP_TEXT = 0x20,
  STYP_DATA = 0x40,
  STYP_BSS = 0x80,
  PageSize = 0x1000,
  FileHdrSize = 20,
  AoutHdrSize = 28,
  ScnHdrSize = 40,
  NumSections = 3,
  HeaderSize = FileHdrSize + AoutHdrSize + NumSections * ScnHdrSize,
  SymEntSize = 18,
};
enum : uint8_t { C_EXT = 2, C_STAT = 3 };
enum : uint16_t { T_FUNC = 0x20 }; // DT_FCN << 4: a function returning int
} // namespace

static void put8(std::string &Out, uint8_t V) { Out += char(V); }

static void put16(std::string &Out, uint16_t V) {
  char B[2];
  support::endian::write16le(B, V);
  Out.append(B, 2);
}

static void put32(std::string &Out, uint32_t V) {
  char B[4];
  support::endian::write32le(B, V);
  Out.append(B, 4);
}

static void putName(std::string &Out, StringRef Name) {
  std::string N = Name.str();
  N.resize(8, '\0');
  Out += N;
}

static void putSection(std::string &Out, StringRef Name, uint32_t Addr,
                       uint32_t Size, uint32_t FileOff, uint32_t Flags) {
  putName(Out, Name);
  put32(Out, Addr); // s_paddr
  put32(Out, Addr); // s_vaddr
  put32(Out, Size);
  put32(Out, FileOff);
  put32(Out, 0); // s_relptr
  put32(Out, 0); // s_lnnoptr
  put16(Out, 0); // s_nreloc
  put16(Out, 0); // s_nlnno
  put32(Out, Flags);
}

static uint16_t parseMagic(StringRef S) {
  if (S == "aixps2")
    return 0x175;
  if (S == "i386")
    return 0x14c;
  uint16_t V;
  if (S.getAsInteger(0, V))
    fail("unknown magic '" + S + "'");
  return V;
}

int main(int argc, char **argv) {
  InitLLVM X(argc, argv);
  ToolName = argv[0];
  cl::HideUnrelatedOptions(Cat);
  cl::ParseCommandLineOptions(
      argc, argv,
      "Convert an i386 ELF program to a System V COFF executable\n");
  uint16_t FileMagic = parseMagic(Magic);

  auto BufOrErr = MemoryBuffer::getFile(InputFile);
  if (!BufOrErr)
    fail(InputFile + ": " + BufOrErr.getError().message());
  StringRef Buf = (*BufOrErr)->getBuffer();
  if (Buf.size() < ELF::EI_NIDENT || !Buf.starts_with(ELF::ElfMagic) ||
      Buf[ELF::EI_CLASS] != ELF::ELFCLASS32 ||
      Buf[ELF::EI_DATA] != ELF::ELFDATA2LSB)
    fail(InputFile + ": not a 32-bit little-endian ELF file");
  auto ObjOrErr = ELFFile<ELFT>::create(Buf);
  if (!ObjOrErr)
    fail(InputFile + ": " + toString(ObjOrErr.takeError()));
  const ELFFile<ELFT> &Obj = *ObjOrErr;
  const auto &Hdr = Obj.getHeader();
  if (Hdr.e_machine != ELF::EM_386)
    fail(InputFile + ": not an i386 ELF file");
  if (Hdr.e_type != ELF::ET_EXEC)
    fail(InputFile + ": not a static executable");

  auto SecsOrErr = Obj.sections();
  if (!SecsOrErr)
    fail(toString(SecsOrErr.takeError()));
  auto Secs = *SecsOrErr;

  // Allocated sections, in address order.
  SmallVector<unsigned> Alloc;
  for (unsigned I = 0; I < Secs.size(); ++I) {
    const Elf_Shdr &S = Secs[I];
    if (!(S.sh_flags & ELF::SHF_ALLOC) || S.sh_size == 0)
      continue;
    if (S.sh_flags & ELF::SHF_TLS)
      fail("thread-local data isn't supported in COFF programs");
    if (S.sh_type == ELF::SHT_DYNAMIC || S.sh_type == ELF::SHT_DYNSYM)
      fail("dynamic sections found; link the program statically");
    Alloc.push_back(I);
  }
  if (Alloc.empty())
    fail(InputFile + ": no code");
  llvm::stable_sort(Alloc, [&](unsigned A, unsigned B) {
    return Secs[A].sh_addr < Secs[B].sh_addr;
  });

  // Text: everything before the first writable section. Data: the
  // writable sections with contents. Bss: those without, at the end.
  uint64_t TextBase = Secs[Alloc.front()].sh_addr;
  uint64_t TextEnd = TextBase, DataStart = 0, BssStart = 0, End = TextBase;
  bool InData = false, InBss = false;
  for (unsigned I : Alloc) {
    const Elf_Shdr &S = Secs[I];
    Expected<StringRef> Name = Obj.getSectionName(S);
    if (!Name)
      fail(toString(Name.takeError()));
    if (S.sh_addr < End)
      fail("section " + *Name + " overlaps the one before it");
    bool Write = S.sh_flags & ELF::SHF_WRITE;
    if (S.sh_type == ELF::SHT_NOBITS) {
      if (!Write)
        fail("section " + *Name + " has no contents but isn't writable");
      if (!InData) {
        InData = true;
        DataStart = S.sh_addr;
      }
      if (!InBss)
        BssStart = End;
      InBss = true;
    } else if (Write) {
      if (InBss)
        fail("section " + *Name +
             " has contents but comes after the bss; COFF programs keep "
             "all uninitialized data at the end");
      if (!InData) {
        InData = true;
        DataStart = S.sh_addr;
      }
    } else {
      if (InData)
        fail("read-only section " + *Name +
             " comes after the data; put it in the text");
      TextEnd = S.sh_addr + S.sh_size;
    }
    End = S.sh_addr + S.sh_size;
  }
  if (!InData)
    DataStart = BssStart = End = TextEnd;
  if (!InBss)
    BssStart = End;
  if (End > UINT32_MAX)
    fail("the program doesn't fit in 32 bits");

  uint32_t TLen = TextEnd - TextBase, DLen = BssStart - DataStart,
           BLen = End - BssStart;
  uint32_t TextOff = TextBase % PageSize, DataOff = TextOff + TLen;
  if (TextOff < HeaderSize)
    fail("the text starts at " + utohexstr(TextBase, false, 0) +
         "; it must start at least " + Twine(HeaderSize) +
         " bytes past a page boundary, to leave room for the headers in "
         "the first page of the file");
  if (InData && DataStart % PageSize != DataOff % PageSize)
    fail("the data starts at " + utohexstr(DataStart, false, 0) +
         " but its offset in the file is " + utohexstr(DataOff, false, 0) +
         "; the two must be the same modulo 4K (link it at 0x400000 plus "
         "the text's end modulo 4K)");
  if (Hdr.e_entry < TextBase || Hdr.e_entry >= TextEnd)
    fail("the entry point isn't in the text");

  std::vector<uint8_t> Text(TLen, 0), Data(DLen, 0);
  for (unsigned I : Alloc) {
    const Elf_Shdr &S = Secs[I];
    if (S.sh_type == ELF::SHT_NOBITS)
      continue;
    auto Contents = Obj.getSectionContents(S);
    if (!Contents)
      fail(toString(Contents.takeError()));
    if (S.sh_addr < TextEnd)
      llvm::copy(*Contents, Text.begin() + (S.sh_addr - TextBase));
    else
      llvm::copy(*Contents, Data.begin() + (S.sh_addr - DataStart));
  }

  // The symbol table: functions and data, with the sections numbered 1
  // (text), 2 (data) and 3 (bss), and names longer than eight characters
  // in the string table after it.
  std::string SymOut, StrOut;
  uint32_t NumSyms = 0;
  if (Symbols) {
    auto SymTabSec = llvm::find_if(
        Secs, [](const Elf_Shdr &S) { return S.sh_type == ELF::SHT_SYMTAB; });
    if (SymTabSec != Secs.end()) {
      auto Syms = Obj.symbols(&*SymTabSec);
      auto StrTab = Obj.getStringTableForSymtab(*SymTabSec);
      if (Syms && StrTab)
        for (const auto &Sym : *Syms) {
          unsigned T = Sym.getType();
          if (T != ELF::STT_FUNC && T != ELF::STT_OBJECT &&
              T != ELF::STT_NOTYPE)
            continue;
          if (Sym.st_shndx == ELF::SHN_UNDEF ||
              Sym.st_shndx >= ELF::SHN_LORESERVE)
            continue;
          auto Name = Sym.getName(*StrTab);
          if (!Name || Name->empty() || Name->starts_with(".L"))
            continue;
          uint64_t A = Sym.st_value;
          int16_t Scn;
          if (A >= TextBase && A < TextEnd)
            Scn = 1;
          else if (InData && A >= DataStart && A < BssStart)
            Scn = 2;
          else if (InData && A >= BssStart && A <= End)
            Scn = 3;
          else
            continue;
          if (Name->size() <= 8) {
            putName(SymOut, *Name);
          } else {
            put32(SymOut, 0);
            put32(SymOut, 4 + StrOut.size());
            StrOut += Name->str();
            StrOut += '\0';
          }
          put32(SymOut, uint32_t(A));
          put16(SymOut, uint16_t(Scn));
          put16(SymOut, T == ELF::STT_FUNC ? T_FUNC : 0);
          put8(SymOut, Sym.getBinding() == ELF::STB_LOCAL ? C_STAT : C_EXT);
          put8(SymOut, 0); // no auxiliary entries
          ++NumSyms;
        }
    }
  }

  uint16_t Flags = F_RELFLG | F_EXEC | F_LNNO | F_AR32WR;
  if (FileMagic == 0x175)
    Flags |= F_AIXPS2;
  if (!NumSyms)
    Flags |= F_LSYMS;

  std::string Out;
  put16(Out, FileMagic);
  put16(Out, NumSections);
  put32(Out, 0); // f_timdat: none, so the output is reproducible
  put32(Out, NumSyms ? DataOff + DLen : 0);
  put32(Out, NumSyms);
  put16(Out, AoutHdrSize);
  put16(Out, Flags);

  put16(Out, ZMAGIC);
  put16(Out, 0); // vstamp
  put32(Out, TLen);
  put32(Out, DLen);
  put32(Out, BLen);
  put32(Out, Hdr.e_entry);
  put32(Out, TextBase);
  put32(Out, DataStart);

  putSection(Out, ".text", TextBase, TLen, TextOff, STYP_TEXT);
  putSection(Out, ".data", DataStart, DLen, DLen ? DataOff : 0, STYP_DATA);
  putSection(Out, ".bss", BssStart, BLen, 0, STYP_BSS);
  Out.resize(TextOff, '\0');
  Out.append(reinterpret_cast<const char *>(Text.data()), Text.size());
  Out.append(reinterpret_cast<const char *>(Data.data()), Data.size());
  if (NumSyms) {
    Out += SymOut;
    put32(Out, 4 + StrOut.size());
    Out += StrOut;
  }

  if (Verbose)
    outs() << "text " << TLen << ", data " << DLen << ", bss " << BLen
           << " bytes, " << NumSyms << " symbols\n";

  auto BufOut = FileOutputBuffer::create(OutputFile, Out.size(),
                                         FileOutputBuffer::F_executable);
  if (!BufOut)
    fail(OutputFile + ": " + toString(BufOut.takeError()));
  llvm::copy(Out, (*BufOut)->getBufferStart());
  if (Error E = (*BufOut)->commit())
    fail(OutputFile + ": " + toString(std::move(E)));
  return 0;
}
