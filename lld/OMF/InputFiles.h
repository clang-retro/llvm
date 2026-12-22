//===- InputFiles.h ---------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The input files of the OMF linker: OMF object files, and archives of them.
// The linker places the data of each object in chunks: one for each segment
// of the object, and one for each COMDAT that it keeps.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_INPUTFILES_H
#define LLD_OMF_INPUTFILES_H

#include "lld/Common/LLVM.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Object/Archive.h"
#include "llvm/Object/OMFObjectFile.h"
#include <memory>
#include <vector>

namespace lld::omf {
class ObjFile;
class OutputSegment;
class Symbol;
struct Group;

using Relocation = llvm::object::OMFObjectFile::Relocation;

/// A part of the program image that the linker places as a unit: the part of
/// a segment that one object defines, or a COMDAT.
class Chunk {
public:
  ObjFile *file;
  llvm::StringRef name;      ///< The segment name or the COMDAT name.
  llvm::StringRef className; ///< The class of the segment.
  llvm::ArrayRef<uint8_t> data;
  llvm::ArrayRef<Relocation> relocs;
  uint32_t size = 0;
  uint32_t align = 1;  ///< In bytes.
  uint8_t combine = 0; ///< The OMF combine type of the segment.
  /// The bytes of the chunk go in the file. A chunk without data, such as
  /// the part of _BSS of an object, is not written when it is at the end.
  bool hasData = false;
  bool isComdat = false;
  /// An absolute segment: at a fixed frame, with no bytes in the image.
  bool absolute = false;
  uint16_t frame = 0; ///< The frame number of an absolute segment.
  /// Kept in the output. --gc-sections clears this for unused chunks, and
  /// symbol resolution for the copies of a COMDAT that it drops.
  bool live = true;
  /// A copy of a COMDAT that symbol resolution dropped. It stays dead.
  bool discarded = false;
  /// For a COMDAT: the segment chunk of the same object that holds it.
  Chunk *base = nullptr;
  /// The COMDATs allocated in this segment chunk, placed after it.
  std::vector<Chunk *> comdats;

  OutputSegment *osec = nullptr;
  uint32_t addr = 0; ///< The address from the start of the image.

  /// True for code, which --gc-sections can remove: segments of a class
  /// whose name ends in CODE.
  bool isCode() const { return className.ends_with_insensitive("CODE"); }
  /// The chunk can be removed when nothing refers to it.
  bool isRemovable() const { return isComdat || isCode(); }

  /// The name for diagnostics: the object and the segment or COMDAT.
  std::string getDisplayName() const;
};

/// The base class of the input files.
class InputFile {
public:
  enum Kind { ObjKind, ArchiveKind };

  virtual ~InputFile() = default;
  Kind kind() const { return fileKind; }
  llvm::StringRef getName() const { return mb.getBufferIdentifier(); }

  llvm::MemoryBufferRef mb;
  /// For an archive member: the name of the archive, for diagnostics.
  std::string archiveName;

protected:
  InputFile(Kind k, llvm::MemoryBufferRef m) : mb(m), fileKind(k) {}

private:
  const Kind fileKind;
};

/// An OMF object file.
class ObjFile : public InputFile {
public:
  explicit ObjFile(llvm::MemoryBufferRef m, llvm::StringRef archiveName = "");
  static bool classof(const InputFile *f) { return f->kind() == ObjKind; }

  /// Read the object and add its symbols to the symbol table.
  void parse();

  const llvm::object::OMFObjectFile &getObj() const { return *obj; }

  /// The chunk of each segment, by segment index.
  std::vector<Chunk *> segments;
  /// The chunk of each COMDAT, by COMDAT index.
  std::vector<Chunk *> comdats;
  /// The symbol of each entry of the object's symbol list.
  std::vector<Symbol *> symbols;
  /// The group of each group index (index 0 is no group).
  std::vector<Group *> groups;

  /// "archive(member)" or the file name.
  std::string toString() const;

private:
  std::unique_ptr<llvm::object::OMFObjectFile> obj;
  /// The symbols that only this object can refer to (LPUBDEF, LCOMDAT).
  llvm::StringMap<Symbol *> localSymbols;
};

/// An archive of OMF objects. The linker loads a member when it defines a
/// symbol that the program needs.
class ArchiveFile : public InputFile {
public:
  explicit ArchiveFile(llvm::MemoryBufferRef m) : InputFile(ArchiveKind, m) {}
  static bool classof(const InputFile *f) { return f->kind() == ArchiveKind; }

  /// Read the archive's symbol table and add lazy symbols for its names.
  void parse();
  /// Load the member that defines sym, if it was not loaded yet.
  void fetch(const llvm::object::Archive::Symbol &sym);

private:
  std::unique_ptr<llvm::object::Archive> file;
  llvm::DenseSet<uint64_t> seen; ///< Offsets of the members loaded.
};

/// Make an input file from a buffer: an object or an archive.
InputFile *createInputFile(llvm::MemoryBufferRef mb);
} // namespace lld::omf

namespace lld {
std::string toString(const omf::InputFile *file);
} // namespace lld

#endif
