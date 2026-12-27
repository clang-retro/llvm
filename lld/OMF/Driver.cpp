//===- Driver.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// omf-ld: a linker for 16-bit DOS, Windows and OS/2 programs. It takes OMF
// objects, as clang makes them for the i8086 targets, and archives of them,
// and writes a DOS MZ executable or .COM program, or a 16-bit Windows or
// OS/2 1.x NE program or DLL.
//
// Archives are searched as DOS linkers search libraries: a member is loaded
// whenever it defines a name that the program needs, whatever the order of
// the archives on the command line.
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "Directives.h"
#include "InputFiles.h"
#include "LX.h"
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
  void readNEConfig(opt::InputArgList &args);
  std::vector<Import> readImports(opt::InputArgList &args);
  void addImports(opt::InputArgList &args);
  void linkELF(opt::InputArgList &args);
  void linkCOFF(opt::InputArgList &args);
  void createFiles(opt::InputArgList &args);
  void addFile(StringRef path);
  void addLibrary(StringRef name);
  void reportUndefined();
};
} // namespace

/// Parse the command line, with response files (@file) expanded and the
/// directives of the Watcom linkers changed into options.
opt::InputArgList OMFOptTable::parse(ArrayRef<const char *> argv) {
  SmallVector<const char *, 256> vec(argv.data(), argv.data() + argv.size());
  expandArgs(vec);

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

static std::optional<std::string> findLibrary(StringRef name);
static std::vector<std::pair<StringRef, StringRef>>
readAliases(opt::InputArgList &args);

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
  if (std::optional<std::string> path = findLibrary(name))
    addFile(saver().save(*path));
  else
    error("unable to find library -l" + name);
}

/// Find a library in the search paths (-L): libNAME.a, NAME.lib or NAME.a,
/// or the file NAME for ":NAME".
///
/// \param name The name after -l.
/// \return The path, or nothing if no search path has it.
static std::optional<std::string> findLibrary(StringRef name) {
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
      if (sys::fs::exists(path))
        return std::string(path);
    }
  return std::nullopt;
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
    else if (s == "windows")
      ctx.arg.format = OutputFormat::Windows;
    else if (s == "os2")
      ctx.arg.format = OutputFormat::OS2;
    else if (s == "le")
      ctx.arg.format = OutputFormat::LE;
    else if (s == "lx")
      ctx.arg.format = OutputFormat::LX;
    else if (s == "vxd")
      ctx.arg.format = OutputFormat::VxD;
    else
      error("unknown --format value: " + s +
            " (expected exe, com, windows, os2, le, lx or vxd)");
  }
  if (const opt::Arg *arg = args.getLastArg(OPT_vxd_type_eq)) {
    StringRef s = arg->getValue();
    if (ctx.arg.format != OutputFormat::VxD)
      error("--vxd-type needs --format=vxd");
    else if (s == "win31")
      ctx.arg.vxdType = VxDType::Win31;
    else if (s == "static")
      ctx.arg.vxdType = VxDType::Static;
    else if (s == "dynamic")
      ctx.arg.vxdType = VxDType::Dynamic;
    else
      error("unknown --vxd-type value: " + s +
            " (expected win31, static or dynamic)");
  }

  // A 16-bit stack is at most 64 KiB; a 32-bit one at most 1 GiB.
  bool flat =
      ctx.arg.format == OutputFormat::LE || ctx.arg.format == OutputFormat::LX;
  if (const opt::Arg *arg = args.getLastArg(OPT_stack)) {
    StringRef s = arg->getValue();
    uint64_t size;
    if (s.getAsInteger(0, size) || size > (flat ? 0x40000000 : 0x10000))
      error("invalid --stack value: " + s);
    else
      ctx.arg.stackSize = size;
  }

  readNEConfig(args);

  StringRef limit = args.getLastArgValue(OPT_error_limit);
  if (!limit.empty()) {
    unsigned n;
    if (limit.getAsInteger(10, n))
      error("invalid --error-limit value: " + limit);
    else
      errorHandler().errorLimit = n;
  }
}

/// Read a number option.
///
/// \param args The options.
/// \param id   The option.
/// \param max  The largest value allowed.
/// \param out  Set to the value, if the option is given and valid.
static void getNumber(opt::InputArgList &args, unsigned id, uint64_t max,
                      uint32_t &out) {
  const opt::Arg *arg = args.getLastArg(id);
  if (!arg)
    return;
  StringRef s = arg->getValue();
  uint64_t n;
  if (s.getAsInteger(0, n) || n > max)
    error("invalid value for " + arg->getSpelling() + ": " + s);
  else
    out = n;
}

/// Read the options of NE output into ctx.arg, and the exports into
/// ctx.exports. They are errors for DOS output.
void LinkerDriver::readNEConfig(opt::InputArgList &args) {
  bool vxd = ctx.arg.format == OutputFormat::VxD;
  bool flat = ctx.arg.format == OutputFormat::LE ||
              ctx.arg.format == OutputFormat::LX || vxd;
  bool ne = ctx.arg.format == OutputFormat::Windows ||
            ctx.arg.format == OutputFormat::OS2;
  static const unsigned neOptions[] = {
      OPT_alignment,     OPT_app_type,      OPT_description, OPT_dll,
      OPT_export,        OPT_heap,          OPT_import,      OPT_init_instance,
      OPT_module_name,   OPT_multiple_data, OPT_protmode,    OPT_resource,
      OPT_segment_flags, OPT_stub,          OPT_windows_version};
  // The options of NE output that LE and LX output do not have.
  static const unsigned neOnlyOptions[] = {OPT_alignment, OPT_multiple_data,
                                           OPT_protmode, OPT_resource,
                                           OPT_windows_version};
  if (!ne && !flat) {
    for (unsigned id : neOptions)
      for (const opt::Arg *arg : args.filtered(id))
        error(arg->getSpelling() + " needs --format=windows or --format=os2");
  }
  // A VxD has a module name, a description, a stub and its DDB export.
  if (vxd)
    for (unsigned id : neOptions)
      if (id != OPT_description && id != OPT_export && id != OPT_module_name &&
          id != OPT_stub)
        for (const opt::Arg *arg : args.filtered(id))
          error(arg->getSpelling() + " is not an option for --format=vxd");
  if (flat && !vxd)
    for (unsigned id : neOnlyOptions)
      for (const opt::Arg *arg : args.filtered(id))
        error(arg->getSpelling() + " needs --format=windows or --format=os2");
  if (ctx.arg.format != OutputFormat::LX)
    for (const opt::Arg *arg : args.filtered(OPT_term_instance))
      error(arg->getSpelling() + " needs --format=lx");
  if (!ne && !flat)
    return;
  ctx.arg.termInstance = args.hasArg(OPT_term_instance);

  ctx.arg.dll = args.hasArg(OPT_dll);
  ctx.arg.protmode = args.hasArg(OPT_protmode);
  ctx.arg.initInstance = args.hasArg(OPT_init_instance);
  ctx.arg.multipleData = args.hasArg(OPT_multiple_data);
  getNumber(args, OPT_heap, 0xffff, ctx.arg.heapSize);
  ctx.arg.description = args.getLastArgValue(OPT_description).str();
  ctx.arg.moduleName = args.getLastArgValue(OPT_module_name).str();
  ctx.arg.stub = args.getLastArgValue(OPT_stub).str();
  ctx.arg.resourceFile = args.getLastArgValue(OPT_resource).str();
  // OS/2 keeps resources in segments of their own, which os2rc.py of the
  // OS/2 SDK adds after the link.
  if (!ctx.arg.resourceFile.empty() &&
      ctx.arg.format == OutputFormat::OS2)
    error("--resource: only Windows resources are supported; add OS/2 "
          "resources after the link");

  uint32_t align = 0;
  getNumber(args, OPT_alignment, 0x8000, align);
  if (align && !isPowerOf2_32(align))
    error("--alignment must be a power of 2");
  else if (align)
    ctx.arg.alignShift = std::max(1u, Log2_32(align));

  if (const opt::Arg *arg = args.getLastArg(OPT_app_type)) {
    StringRef s = arg->getValue();
    if (s == "fullscreen")
      ctx.arg.appType = AppType::FullScreen;
    else if (s == "compatible")
      ctx.arg.appType = AppType::Compatible;
    else if (s == "pm")
      ctx.arg.appType = AppType::PM;
    else
      error("unknown --app-type value: " + s);
  }

  // The version as major.minor, where minor is 2 digits: 3.1 is 3.10.
  if (const opt::Arg *arg = args.getLastArg(OPT_windows_version)) {
    StringRef s = arg->getValue();
    auto [major, minor] = s.split('.');
    unsigned ma = 0, mi = 0;
    if (major.getAsInteger(10, ma) || ma > 255 ||
        (!minor.empty() && minor.getAsInteger(10, mi)) || mi > 99)
      error("invalid --windows-version value: " + s);
    else
      ctx.arg.windowsVersion =
          (ma << 8) | (minor.size() == 1 ? mi * 10 : mi);
  }

  // NAME[.ORD][=SYM][,resident][,private]
  for (const opt::Arg *arg : args.filtered(OPT_export)) {
    SmallVector<StringRef, 3> parts;
    StringRef(arg->getValue()).split(parts, ',');
    ExportSpec e;
    auto [name, internal] = parts[0].split('=');
    auto [base, ord] = name.rsplit('.');
    unsigned n = 0;
    if (name.contains('.') && !ord.getAsInteger(10, n)) {
      if (n == 0 || n > 0xffff)
        error("invalid ordinal in --export=" + StringRef(arg->getValue()));
      e.name = base;
      e.ordinal = n;
    } else {
      e.name = name;
    }
    e.internal = internal;
    for (StringRef p : ArrayRef(parts).drop_front()) {
      if (p == "resident")
        e.resident = true;
      else if (p == "private")
        e.isPrivate = true;
      else
        error("unknown attribute in --export=" + StringRef(arg->getValue()) +
              ": " + p);
    }
    if (e.name.empty())
      error("--export: expected a name");
    ctx.exports.push_back(e);
  }

  // code|data|class=NAME|NAME:ATTR,...
  for (const opt::Arg *arg : args.filtered(OPT_segment_flags)) {
    auto [what, attrs] = StringRef(arg->getValue()).split(':');
    SegmentRule rule;
    if (what == "code")
      rule.kind = SegmentRule::Code;
    else if (what == "data")
      rule.kind = SegmentRule::Data;
    else if (what.consume_front("class="))
      rule.kind = SegmentRule::Class;
    else
      rule.kind = SegmentRule::Segment;
    rule.name = what;
    SmallVector<StringRef, 4> words;
    attrs.split(words, ',', -1, false);
    for (StringRef w : words) {
      uint16_t set, clear;
      if (!segmentAttribute(w, set, clear)) {
        error("unknown segment attribute in --segment-flags: " + w);
        continue;
      }
      rule.set = (rule.set & ~clear) | set;
      rule.clear = (rule.clear & ~set) | clear;
    }
    ctx.arg.segmentRules.push_back(rule);
  }
}

/// Read the --import options: NAME=MODULE, NAME=MODULE.ORDINAL or
/// NAME=MODULE.ENTRY.
std::vector<Import> LinkerDriver::readImports(opt::InputArgList &args) {
  std::vector<Import> imports;
  for (const opt::Arg *arg : args.filtered(OPT_import)) {
    auto [name, target] = StringRef(arg->getValue()).split('=');
    auto [module, entry] = target.split('.');
    unsigned ordinal = 0;
    if (!entry.empty() && isDigit(entry[0]) &&
        (entry.getAsInteger(10, ordinal) || ordinal == 0 ||
         ordinal > 0xffff)) {
      error("invalid ordinal in --import=" + StringRef(arg->getValue()));
      continue;
    }
    if (name.empty() || module.empty()) {
      error("invalid --import=" + StringRef(arg->getValue()) +
            " (expected <symbol>=<module>[.<ordinal>|.<name>])");
      continue;
    }
    imports.push_back({name, module, ordinal ? StringRef() : entry, ordinal});
  }
  return imports;
}

/// Add the --import symbols to the symbol table.
void LinkerDriver::addImports(opt::InputArgList &args) {
  for (const Import &imp : readImports(args))
    ctx.symtab->addImport(imp.name, imp.module, imp.entry, imp.ordinal);
  for (auto [name, target] : readAliases(args))
    ctx.symtab->addAlias(name, nullptr, target);
}

/// Read the --alias options: NAME=TARGET.
///
/// \param args The options.
/// \return Each alias: its name and its target.
static std::vector<std::pair<StringRef, StringRef>>
readAliases(opt::InputArgList &args) {
  std::vector<std::pair<StringRef, StringRef>> out;
  for (const opt::Arg *arg : args.filtered(OPT_alias)) {
    auto [name, target] = StringRef(arg->getValue()).split('=');
    if (name.empty() || target.empty())
      error(Twine("--alias: expected NAME=TARGET: ") + arg->getValue());
    else
      out.push_back({name, target});
  }
  return out;
}

/// LE and LX output: link the ELF objects with lld's ELF linker, then write
/// the result. The inputs, -L and -l go to the ELF linker in their order.
void LinkerDriver::linkELF(opt::InputArgList &args) {
  std::vector<std::string> elfArgs;
  for (const opt::Arg *arg : args) {
    switch (arg->getOption().getID()) {
    case OPT_INPUT:
      elfArgs.push_back(arg->getValue());
      break;
    case OPT_library:
      elfArgs.push_back(std::string("-l") + arg->getValue());
      break;
    case OPT_library_path:
      elfArgs.push_back(std::string("-L") + arg->getValue());
      break;
    // The ELF linker does the LTO.
    case OPT_mllvm:
      elfArgs.push_back("-mllvm");
      elfArgs.push_back(arg->getValue());
      break;
    case OPT_plugin_opt_eq:
    case OPT_lto_opt:
    case OPT_thinlto_opt:
    case OPT_fat_lto_objects:
      elfArgs.push_back(arg->getAsString(args));
      break;
    }
  }
  for (auto [name, target] : readAliases(args))
    elfArgs.push_back(("--defsym=" + name + "=" + target).str());
  std::vector<Import> imports = readImports(args);
  if (errorCount())
    return;
  linkLX(elfArgs, imports);
}

/// VxD output: link the COFF objects with lld's COFF linker, then write the
/// VxD.
void LinkerDriver::linkCOFF(opt::InputArgList &args) {
  std::vector<std::string> inputs;
  for (const opt::Arg *arg : args) {
    switch (arg->getOption().getID()) {
    case OPT_INPUT:
      inputs.push_back(arg->getValue());
      break;
    case OPT_library:
      if (std::optional<std::string> path = findLibrary(arg->getValue()))
        inputs.push_back(*path);
      else
        error(Twine("unable to find library -l") + arg->getValue());
      break;
    }
  }
  std::vector<std::string> aliases;
  for (auto [name, target] : readAliases(args))
    aliases.push_back((name + "=" + target).str());
  if (errorCount())
    return;
  linkVxD(inputs, aliases);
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
    parser.printHelp(
        lld::outs(), (std::string(argsArr[0]) + " [options] file...").c_str(),
        "LLVM Linker for DOS, Windows and OS/2 (OMF, NE, LE, LX and VxD)",
        false);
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

  if (ctx.arg.format == OutputFormat::LE ||
      ctx.arg.format == OutputFormat::LX) {
    linkELF(args);
    return;
  }
  if (ctx.arg.format == OutputFormat::VxD) {
    linkCOFF(args);
    return;
  }

  for (const opt::Arg *arg :
       args.filtered(OPT_mllvm, OPT_plugin_opt_eq, OPT_lto_opt,
                     OPT_thinlto_opt, OPT_fat_lto_objects))
    warn(arg->getAsString(args) +
         ": ignored: LTO needs --format=le or --format=lx");

  ctx.symtab = make<SymbolTable>();
  addImports(args);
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
