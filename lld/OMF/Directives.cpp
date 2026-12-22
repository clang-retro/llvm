//===- Directives.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// omf-ld reads the directives of the Watcom linkers (wlink and JWlink), so
// that the directive files of the SDKs, such as the import lists of the
// Windows API, work with it. A response file (@file) can hold options and
// directives; "#" starts a comment to the end of the line.
//
// Each directive becomes an option:
//
//   import NAME MODULE[.ORD|.ENTRY]      --import=NAME=MODULE[.ORD|.ENTRY]
//   export NAME[.ORD] [=SYM] [resident] [private]
//                                        --export=NAME[.ORD][=SYM][,...]
//   segment type code|data ATTR...       --segment-flags=code|data:ATTR,...
//   segment class NAME ATTR...           --segment-flags=class=NAME:ATTR,...
//   segment NAME ATTR...                 --segment-flags=NAME:ATTR,...
//   format windows|os2|dos [le|lx|vxd] [dll] [com] [dynamic|static]
//          [pm|pmcompatible|fullscreen]
//          [initinstance] [terminstance] --format=, --dll, --app-type=, ...
//   option description TEXT              --description=TEXT
//   option heapsize=N, stack=N, version=V, protmode, modname=N, stub=F,
//          resource=F, map[=F], manyautodata, alignment=N, start=SYM
//   name FILE                            -o FILE
//   file FILE[,FILE]                     FILE
//   library FILE[,FILE]                  FILE
//   libpath DIR                          -L DIR
//
// Lists take commas, as in "import A M.1, B M.2". Keywords can be
// abbreviated as in the Watcom linkers. "debug", "disable" and the options
// that make no difference here (quiet, eliminate, caseexact, ...) are
// ignored.
//
//===----------------------------------------------------------------------===//

#include "Directives.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/MemoryBuffer.h"

using namespace llvm;
using namespace lld;
using namespace lld::omf;

/// True if word is keyword, or an abbreviation of it that is at least
/// minLength characters long (the capital letters of the Watcom manuals).
static bool matches(StringRef word, StringRef keyword, size_t minLength) {
  return word.size() >= minLength && word.size() <= keyword.size() &&
         keyword.starts_with_insensitive(word);
}

// The NE segment flags.
static constexpr uint16_t segMovable = 0x0010, segPure = 0x0020,
                          segPreload = 0x0040, segReadOnly = 0x0080,
                          segConforming = 0x0200, segDiscard = 0x1000,
                          segLevelMask = 0x0c00, segLevel2 = 0x0800;

bool lld::omf::segmentAttribute(StringRef word, uint16_t &set,
                                uint16_t &clear) {
  struct Attr {
    StringRef keyword;
    size_t minLength;
    uint16_t set, clear;
  };
  static const Attr attrs[] = {
      {"preload", 2, segPreload, 0},
      {"loadoncall", 2, 0, segPreload},
      {"iopl", 1, segLevel2, segLevelMask},
      {"noiopl", 3, segLevelMask, 0},
      {"executeonly", 8, segReadOnly, 0},
      {"executeread", 8, 0, segReadOnly},
      {"shared", 2, segPure, 0},
      {"nonshared", 4, 0, segPure},
      {"readonly", 5, segReadOnly, 0},
      {"readwrite", 5, 0, segReadOnly},
      {"conforming", 3, segConforming, 0},
      {"nonconforming", 5, 0, segConforming},
      {"moveable", 3, segMovable, 0},
      {"movable", 3, segMovable, 0},
      {"fixed", 3, 0, segMovable},
      {"discardable", 3, segDiscard, 0},
      {"nondiscardable", 4, 0, segDiscard},
  };
  for (const Attr &a : attrs)
    if (matches(word, a.keyword, a.minLength)) {
      set = a.set;
      clear = a.clear;
      return true;
    }
  return false;
}

/// Remove the comments of a response file: "#" at the start of a word, to
/// the end of the line. A "#" in quotes is kept.
static std::string stripComments(StringRef text) {
  std::string out;
  out.reserve(text.size());
  char quote = 0;
  bool wordStart = true;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (quote) {
      if (c == quote)
        quote = 0;
    } else if (c == '\'' || c == '"') {
      quote = c;
    } else if (c == '#' && wordStart) {
      while (i < text.size() && text[i] != '\n')
        ++i;
      out.push_back('\n');
      wordStart = true;
      continue;
    }
    wordStart = isSpace(c) || c == ',';
    out.push_back(c);
  }
  return out;
}

/// Expand the response files in args, depth first. A file that holds
/// itself is an error.
static void expandResponseFiles(SmallVectorImpl<const char *> &args,
                                SmallVectorImpl<StringRef> &stack) {
  SmallVector<const char *, 256> out;
  for (const char *arg : args) {
    StringRef s = arg;
    if (!s.starts_with("@") || s.size() == 1) {
      out.push_back(arg);
      continue;
    }
    StringRef path = s.drop_front();
    if (llvm::is_contained(stack, path)) {
      error("response file includes itself: " + path);
      continue;
    }
    ErrorOr<std::unique_ptr<MemoryBuffer>> mb = MemoryBuffer::getFile(path);
    if (!mb) {
      error("cannot open response file " + path + ": " +
            mb.getError().message());
      continue;
    }
    std::string text = stripComments((*mb)->getBuffer());
    SmallVector<const char *, 64> words;
    cl::TokenizeGNUCommandLine(text, saver(), words);
    stack.push_back(path);
    expandResponseFiles(words, stack);
    stack.pop_back();
    llvm::append_range(out, words);
  }
  args.assign(out.begin(), out.end());
}

namespace {
/// Turns the directives in a list of words into options.
class DirectiveReader {
public:
  explicit DirectiveReader(ArrayRef<const char *> words) {
    // A comma is a word of its own, so that lists are easy to read. A word
    // with a space came from quotes, such as a description: it is kept, but
    // a comma after the quotes ("'text',") is a word of its own.
    for (const char *w : words) {
      StringRef s = w;
      if (s.starts_with("-") || s.starts_with("@")) {
        this->words.push_back(s);
        continue;
      }
      if (s.find_first_of(" \t") != StringRef::npos) {
        StringRef text = s.rtrim(',');
        this->words.push_back(text.size() == s.size()
                                  ? s
                                  : saver().save(text));
        for (size_t i = text.size(); i < s.size(); ++i)
          this->words.push_back(",");
        continue;
      }
      while (!s.empty()) {
        auto [head, tail] = s.split(',');
        // Saved, so that each word ends in a NUL as an argument must.
        if (!head.empty())
          this->words.push_back(saver().save(head));
        if (s.size() != head.size())
          this->words.push_back(",");
        s = tail;
      }
    }
  }

  /// Read all words, and return the options.
  SmallVector<const char *, 256> run();

private:
  bool atEnd() const { return pos >= words.size(); }
  StringRef peek() const { return atEnd() ? StringRef() : words[pos]; }
  StringRef next() { return atEnd() ? StringRef() : words[pos++]; }
  /// Take a comma, if one is next.
  bool comma() {
    if (peek() != ",")
      return false;
    ++pos;
    return true;
  }
  void emit(const Twine &option) { out.push_back(saver().save(option).data()); }

  void readImport();
  void readAlias();
  void readExport();
  void readSegment();
  void readFormat();
  void readOption();
  void readFiles(bool library);

  SmallVector<StringRef, 256> words;
  size_t pos = 0;
  SmallVector<const char *, 256> out;
};
} // namespace

/// import NAME MODULE[.ORD|.ENTRY] [, ...]
void DirectiveReader::readImport() {
  do {
    StringRef name = next(), module = next();
    if (name.empty() || module.empty() || name == "," || module == ",") {
      error("import directive: expected a name and a module");
      return;
    }
    emit("--import=" + name + "=" + module);
  } while (comma());
}

/// alias NAME=TARGET [, ...]: NAME is another name for TARGET.
void DirectiveReader::readAlias() {
  do {
    std::string spec = next().str();
    // "NAME=TARGET", "NAME = TARGET" or "NAME =TARGET".
    if (peek() == "=") {
      next();
      spec += "=" + next().str();
    } else if (peek().starts_with("=")) {
      spec += next().str();
    }
    size_t eq = spec.find('=');
    if (eq == 0 || eq == std::string::npos || eq + 1 == spec.size()) {
      error("alias directive: expected NAME=TARGET");
      return;
    }
    emit("--alias=" + spec);
  } while (comma());
}

/// export NAME[.ORD] [=SYM] [resident] [private] [, ...]
void DirectiveReader::readExport() {
  do {
    StringRef name = next();
    if (name.empty() || name == ",") {
      error("export directive: expected a name");
      return;
    }
    std::string spec = name.str();
    // "=SYM", "= SYM" or "NAME=SYM" in one word.
    if (peek() == "=") {
      next();
      spec += "=" + next().str();
    } else if (peek().starts_with("=")) {
      spec += next().str();
    }
    while (!atEnd()) {
      StringRef w = peek();
      if (matches(w, "resident", 3))
        spec += ",resident";
      else if (matches(w, "private", 3))
        spec += ",private";
      else if (!w.empty() && isDigit(w[0]))
        ; // IOPL parameter bytes: only for OS/2 IOPL code, ignored.
      else
        break;
      next();
    }
    emit("--export=" + spec);
  } while (comma());
}

/// segment [type code|data | class NAME | NAME] ATTR... [, ...]
void DirectiveReader::readSegment() {
  do {
    StringRef w = next();
    std::string spec;
    if (matches(w, "type", 1)) {
      StringRef kind = next();
      if (matches(kind, "code", 1))
        spec = "code";
      else if (matches(kind, "data", 1))
        spec = "data";
      else {
        error("segment directive: expected code or data after type, not " +
              kind);
        return;
      }
    } else if (matches(w, "class", 1)) {
      spec = ("class=" + next()).str();
    } else if (!w.empty() && w != ",") {
      spec = w.str();
    } else {
      error("segment directive: expected a segment");
      return;
    }
    char sep = ':';
    uint16_t set, clear;
    while (!atEnd() && segmentAttribute(peek(), set, clear)) {
      spec += sep;
      spec += next().lower();
      sep = ',';
    }
    emit("--segment-flags=" + spec);
  } while (comma());
}

/// format windows|os2|dos [dll] [com] [pm|pmcompatible|fullscreen] ...
void DirectiveReader::readFormat() {
  StringRef kind = next();
  if (matches(kind, "windows", 1))
    emit("--format=windows");
  else if (matches(kind, "os2", 1))
    emit("--format=os2");
  else if (matches(kind, "dos", 1))
    emit("--format=exe");
  else {
    error("format directive: unsupported format " + kind);
    return;
  }
  while (!atEnd()) {
    StringRef w = peek();
    if (matches(w, "dll", 1))
      emit("--dll");
    else if (matches(w, "com", 3))
      emit("--format=com");
    else if (matches(w, "pmcompatible", 3))
      emit("--app-type=compatible");
    else if (matches(w, "pmfullscreen", 3) || matches(w, "fullscreen", 4))
      emit("--app-type=fullscreen");
    else if (matches(w, "pm", 2))
      emit("--app-type=pm");
    else if (matches(w, "initinstance", 5))
      emit("--init-instance");
    else if (matches(w, "terminstance", 5))
      emit("--term-instance");
    else if (w.equals_insensitive("le"))
      emit("--format=le");
    else if (w.equals_insensitive("lx"))
      emit("--format=lx");
    // format windows vxd [dynamic|static]: a VxD, for Windows 3.x without
    // a word.
    else if (w.equals_insensitive("vxd"))
      emit("--format=vxd");
    else if (matches(w, "dynamic", 3))
      emit("--vxd-type=dynamic");
    else if (matches(w, "static", 4))
      emit("--vxd-type=static");
    else if (matches(w, "initglobal", 5) || matches(w, "termglobal", 5) ||
             matches(w, "memory", 3) || matches(w, "font", 2))
      ;
    else
      break;
    next();
  }
}

/// option KEY[=VALUE] [, ...]
void DirectiveReader::readOption() {
  do {
    StringRef w = next();
    auto [key, value] = w.split('=');
    bool hasValue = w.contains('=');
    // "option description 'text'": the value is the next word.
    if (matches(key, "description", 4)) {
      emit("--description=" + (hasValue ? value : next()));
    } else if (matches(key, "heapsize", 1)) {
      emit("--heap=" + value);
    } else if (matches(key, "stack", 2)) {
      emit("--stack=" + value);
    } else if (matches(key, "version", 2)) {
      emit("--windows-version=" + value);
    } else if (matches(key, "protmode", 4)) {
      emit("--protmode");
    } else if (matches(key, "modname", 3)) {
      emit("--module-name=" + value);
    } else if (matches(key, "stub", 4)) {
      emit("--stub=" + value);
    } else if (matches(key, "resource", 3)) {
      emit("--resource=" + value);
    } else if (matches(key, "map", 1)) {
      if (hasValue)
        emit("--Map=" + value);
    } else if (matches(key, "manyautodata", 4)) {
      emit("--multiple-data");
    } else if (matches(key, "alignment", 1)) {
      emit("--alignment=" + value);
    } else if (matches(key, "start", 5)) {
      emit("--entry=" + value);
    } else if (matches(key, "quiet", 1) || matches(key, "eliminate", 2) ||
               matches(key, "caseexact", 1) || matches(key, "verbose", 1) ||
               matches(key, "oneautodata", 3) || matches(key, "nodefaultlibs", 3) ||
               matches(key, "undefsok", 1) || matches(key, "symfile", 3)) {
      // Nothing to do: omf-ld always works this way, or has no such output.
    } else {
      warn("option directive: ignoring unsupported option " + key);
    }
  } while (comma());
}

/// file FILE [, ...] or library FILE [, ...]
void DirectiveReader::readFiles(bool library) {
  do {
    StringRef f = next();
    if (f.empty() || f == ",") {
      error(Twine(library ? "library" : "file") +
            " directive: expected a file");
      return;
    }
    emit(f);
  } while (comma());
}

SmallVector<const char *, 256> DirectiveReader::run() {
  while (!atEnd()) {
    StringRef w = next();
    // An option, and the value of an option that takes a separate one.
    if (w.starts_with("-")) {
      out.push_back(w.data());
      if (StringSwitch<bool>(w)
              .Cases({"-o", "-L", "-l", "-e", "--entry", "-entry", "--Map",
                      "-Map", "--stack", "-stack"},
                     true)
              .Default(false) &&
          !atEnd())
        out.push_back(next().data());
      continue;
    }
    if (w.size() < 2) {
      out.push_back(w.data());
      continue;
    }
    if (matches(w, "import", 3))
      readImport();
    else if (matches(w, "alias", 2))
      readAlias();
    else if (matches(w, "export", 3))
      readExport();
    else if (matches(w, "segment", 3))
      readSegment();
    else if (matches(w, "format", 4))
      readFormat();
    else if (matches(w, "option", 2) || matches(w, "options", 2))
      readOption();
    else if (matches(w, "name", 1) && !atEnd() && w.size() >= 4)
      emit("-o" + next());
    else if (matches(w, "file", 4))
      readFiles(false);
    else if (matches(w, "library", 3))
      readFiles(true);
    else if (matches(w, "libpath", 4))
      emit("-L" + next());
    else if (matches(w, "debug", 1) && w.size() >= 5) {
      // debug [dwarf|watcom|codeview|...] [all|lines|...]: no debug output.
      while (!atEnd() && !peek().starts_with("-") &&
             StringSwitch<bool>(peek().lower())
                 .Cases({"dwarf", "watcom", "codeview", "novell", "all",
                         "lines", "types", "locals", "static", "browser"},
                        true)
                 .Default(false))
        next();
    } else if (matches(w, "disable", 3) && w.size() >= 7) {
      while (comma() || (!atEnd() && isDigit(peek()[0])))
        next();
    } else
      out.push_back(w.data());
  }
  return out;
}

void lld::omf::expandArgs(SmallVectorImpl<const char *> &args) {
  SmallVector<StringRef, 4> stack;
  expandResponseFiles(args, stack);
  SmallVector<const char *, 256> out = DirectiveReader(args).run();
  args.assign(out.begin(), out.end());
}
