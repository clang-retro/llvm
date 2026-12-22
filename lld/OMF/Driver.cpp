//===- Driver.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// omf-ld: a linker for 16-bit DOS programs. It takes OMF objects, as clang
// makes them for the i8086 DOS targets, and archives of them, and writes an
// MZ executable or a .COM program.
//
// Archives are searched as DOS linkers search libraries: a member is loaded
// whenever it defines a name that the program needs, whatever the order of
// the archives on the command line.
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "InputFiles.h"
#include "SymbolTable.h"
#include "Writer.h"
#include "lld/Common/Args.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "lld/Common/Version.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include <optional>

using namespace llvm;
using namespace llvm::opt;
using namespace lld;
using namespace lld::omf;

namespace lld::omf {
Ctx ctx;
} // namespace lld::omf

namespace {
enum {
  OPT_INVALID = 0,
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Options.inc"
#undef OPTION
};

#define OPTTABLE_CODE
#include "Options.inc"
#undef OPTTABLE_CODE

class OMFOptTable : public opt::OptTable {
public:
  OMFOptTable() : opt::OptTable(optionTables()) {}
  opt::InputArgList parse(ArrayRef<const char *> argv);
};

class LinkerDriver {
public:
  void linkerMain(ArrayRef<const char *> args);

private:
  void readConfig(opt::InputArgList &args);
  void createFiles(opt::InputArgList &args);
  void addFile(StringRef path);
  void addLibrary(StringRef name);
  void reportUndefined();
};
} // namespace

/// Parse the command line, with response files (@file) expanded.
opt::InputArgList OMFOptTable::parse(ArrayRef<const char *> argv) {
  SmallVector<const char *, 256> vec(argv.data(), argv.data() + argv.size());
  cl::TokenizerCallback quoting = Triple(sys::getProcessTriple()).isOSWindows()
                                      ? cl::TokenizeWindowsCommandLine
                                      : cl::TokenizeGNUCommandLine;
  cl::ExpandResponseFiles(saver(), quoting, vec);

  unsigned missingIndex, missingCount;
  opt::InputArgList args = ParseArgs(vec, missingIndex, missingCount);
  if (missingCount)
    error(Twine(args.getArgString(missingIndex)) + ": missing argument");
  for (const opt::Arg *arg : args.filtered(OPT_UNKNOWN))
    error("unknown argument: " + arg->getAsString(args));
  return args;
}

/// Read a file into a buffer that lives until the end of the link.
static std::optional<MemoryBufferRef> readFile(StringRef path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> mbOrErr =
      MemoryBuffer::getFile(path, /*IsText=*/false,
                            /*RequiresNullTerminator=*/false);
  if (std::error_code ec = mbOrErr.getError()) {
    error("cannot open " + path + ": " + ec.message());
    return std::nullopt;
  }
  MemoryBufferRef mbref = (*mbOrErr)->getMemBufferRef();
  ctx.buffers.push_back(std::move(*mbOrErr));
  return mbref;
}

/// Add an object or an archive to the link.
void LinkerDriver::addFile(StringRef path) {
  std::optional<MemoryBufferRef> mb = readFile(path);
  if (!mb)
    return;
  InputFile *file = createInputFile(*mb);
  if (!file)
    return;
  if (auto *obj = dyn_cast<ObjFile>(file)) {
    ctx.objects.push_back(obj);
    obj->parse();
  } else {
    cast<ArchiveFile>(file)->parse();
  }
}

/// Find a library (-l) in the search path and add it. "-l:name" names the
/// file; "-lname" looks for libname.a, name.lib and name.a.
void LinkerDriver::addLibrary(StringRef name) {
  SmallVector<std::string, 3> candidates;
  if (name.consume_front(":"))
    candidates.push_back(name.str());
  else
    candidates = {("lib" + name + ".a").str(), (name + ".lib").str(),
                  (name + ".a").str()};
  for (StringRef dir : ctx.arg.searchPaths)
    for (const std::string &file : candidates) {
      SmallString<128> path(dir);
      sys::path::append(path, file);
      if (sys::fs::exists(path)) {
        addFile(path);
        return;
      }
    }
  error("unable to find library -l" + name);
}

/// Read the options into ctx.arg.
void LinkerDriver::readConfig(opt::InputArgList &args) {
  if (const opt::Arg *arg = args.getLastArg(OPT_o))
    ctx.arg.outputFile = arg->getValue();
  ctx.arg.entry = args.getLastArgValue(OPT_entry).str();
  ctx.arg.mapFile = args.getLastArgValue(OPT_Map).str();
  ctx.arg.allowMultipleDefinition = args.hasFlag(
      OPT_allow_multiple_definition, OPT_no_allow_multiple_definition, false);
  ctx.arg.gcSections = args.hasFlag(OPT_gc_sections, OPT_no_gc_sections, false);
  ctx.arg.printGcSections =
      args.hasFlag(OPT_print_gc_sections, OPT_no_print_gc_sections, false);
  ctx.arg.relax = args.hasFlag(OPT_relax, OPT_no_relax, true);
  ctx.arg.verbose = args.hasArg(OPT_verbose);
  for (const opt::Arg *arg : args.filtered(OPT_library_path))
    ctx.arg.searchPaths.push_back(arg->getValue());

  if (const opt::Arg *arg = args.getLastArg(OPT_format_eq)) {
    StringRef s = arg->getValue();
    if (s == "exe")
      ctx.arg.format = OutputFormat::Exe;
    else if (s == "com")
      ctx.arg.format = OutputFormat::Com;
    else
      error("unknown --format value: " + s + " (expected exe or com)");
  }

  if (const opt::Arg *arg = args.getLastArg(OPT_stack)) {
    StringRef s = arg->getValue();
    uint64_t size;
    if (s.getAsInteger(0, size) || size > 0x10000)
      error("invalid --stack value: " + s);
    else
      ctx.arg.stackSize = size;
  }

  StringRef limit = args.getLastArgValue(OPT_error_limit);
  if (!limit.empty()) {
    unsigned n;
    if (limit.getAsInteger(10, n))
      error("invalid --error-limit value: " + limit);
    else
      errorHandler().errorLimit = n;
  }
}

/// Add the input files and libraries, in command-line order.
void LinkerDriver::createFiles(opt::InputArgList &args) {
  for (const opt::Arg *arg : args) {
    switch (arg->getOption().getID()) {
    case OPT_INPUT:
      addFile(arg->getValue());
      break;
    case OPT_library:
      addLibrary(arg->getValue());
      break;
    }
  }
}

/// Report the symbols that the program needs and nothing defines.
void LinkerDriver::reportUndefined() {
  for (Symbol *sym : ctx.symtab->symbols) {
    Symbol *def = sym->resolve();
    if (def->isDefined() || !(sym->used || def->used))
      continue;
    error("undefined symbol: " + sym->name + "\n>>> referenced by " +
          toString(sym->file));
  }
}

void LinkerDriver::linkerMain(ArrayRef<const char *> argsArr) {
  OMFOptTable parser;
  opt::InputArgList args = parser.parse(argsArr.slice(1));

  if (args.hasArg(OPT_help)) {
    parser.printHelp(lld::outs(),
                     (std::string(argsArr[0]) + " [options] file...").c_str(),
                     "LLVM Linker for 16-bit DOS (OMF)", false);
    return;
  }
  if (args.hasArg(OPT_version) || args.hasArg(OPT_v))
    lld::outs() << getLLDVersion() << " (compatible with DOS linkers)\n";
  if (args.hasArg(OPT_version))
    return;

  readConfig(args);
  if (errorCount())
    return;
  if (!args.hasArg(OPT_INPUT) && !args.hasArg(OPT_library)) {
    if (!args.hasArg(OPT_v))
      error("no input files");
    return;
  }

  ctx.symtab = make<SymbolTable>();
  createFiles(args);
  if (errorCount())
    return;

  // The --entry symbol is needed; so are the defaults of weak externals that
  // nothing defines. Loading a member for one can add new weak externals.
  if (!ctx.arg.entry.empty())
    ctx.symtab->addUndefined(saver().save(ctx.arg.entry), nullptr, false);
  while (ctx.symtab->resolveWeakDefaults()) {
  }

  reportUndefined();
  if (errorCount())
    return;

  writeResult();
}

namespace lld::omf {
bool link(ArrayRef<const char *> args, raw_ostream &stdoutOS,
          raw_ostream &stderrOS, bool exitEarly, bool disableOutput) {
  auto *context = new CommonLinkerContext;
  context->e.initialize(stdoutOS, stderrOS, exitEarly, disableOutput);
  context->e.cleanupCallback = []() { ctx.reset(); };
  context->e.logName = args::getFilenameWithoutExe(args[0]);
  context->e.errorLimitExceededMsg = "too many errors emitted, stopping now "
                                     "(use --error-limit=0 to see all errors)";

  ctx.reset();
  LinkerDriver().linkerMain(args);
  return errorCount() == 0;
}
} // namespace lld::omf
