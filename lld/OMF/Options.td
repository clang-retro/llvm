include "llvm/Option/OptParser.td"

// The options of omf-ld, the OMF linker for 16-bit DOS, Windows and OS/2
// programs. They follow the GNU ld spelling, as the other lld linkers do.
// omf-ld also takes the directives of the Watcom linkers (see Directives.cpp),
// and turns them into these options.

// For options whose names are multiple letters, either one dash or two can
// precede the option name.
class F<string name>: Flag<["--", "-"], name>;
class J<string name>: Joined<["--", "-"], name>;

multiclass Eq<string name, string help> {
  def NAME: Separate<["--", "-"], name>;
  def NAME # _eq: Joined<["--", "-"], name # "=">, Alias<!cast<Separate>(NAME)>,
    HelpText<help>;
}

multiclass B<string name, string help1, string help2> {
  def NAME: Flag<["--", "-"], name>, HelpText<help1>;
  def no_ # NAME: Flag<["--", "-"], "no-" # name>, HelpText<help2>;
}

def alias: J<"alias=">, MetaVarName<"<name>=<target>">,
  HelpText<"Make <name> another name for <target>, if no object defines "
           "<name>">;

defm allow_multiple_definition: B<"allow-multiple-definition",
  "Allow multiple definitions: the first one is used",
  "Do not allow multiple definitions (default)">;

defm entry: Eq<"entry", "Use the symbol as the start address of the program">,
  MetaVarName<"<symbol>">;
def: Separate<["-"], "e">, Alias<entry>, HelpText<"Alias for --entry">;

def error_limit: J<"error-limit=">,
  HelpText<"Maximum number of errors to emit before stopping (0 = no limit)">;

def format_eq: J<"format=">, MetaVarName<"[exe,com,windows,os2,le,lx,vxd]">,
  HelpText<"Output format: a DOS MZ executable (exe, the default), a .COM "
           "program (com), a 16-bit Windows or OS/2 1.x NE program or DLL "
           "(windows, os2), or, from 32-bit ELF objects, an LE program for "
           "a DOS extender (le) or an OS/2 LX program or DLL (lx), or, "
           "from 32-bit COFF objects, a Windows VxD (vxd)">;
def vxd_type_eq: J<"vxd-type=">, MetaVarName<"[win31,static,dynamic]">,
  HelpText<"How Windows loads the VxD: from SYSTEM.INI, marked as for "
           "Windows 3.x (win31, the default), or for Windows 95 and later "
           "from SYSTEM.INI (static) or at run time (dynamic)">;

defm gc_sections: B<"gc-sections",
  "Remove unused code segments and COMDATs",
  "Keep unused code segments and COMDATs (default)">;

def help: F<"help">, HelpText<"Print option help">;

// LTO, for LE and LX output. The ELF linker does the LTO, so omf-ld gives
// these options to it as they are.
def mllvm: Separate<["-"], "mllvm">, MetaVarName<"<arg>">,
  HelpText<"LE, LX: give an option to LLVM, also for LTO">;
def plugin_opt_eq: J<"plugin-opt=">, MetaVarName<"<option>">,
  HelpText<"LE, LX: an LTO option, as for ld.lld">;
def lto_opt: J<"lto-">, MetaVarName<"<option>">,
  HelpText<"LE, LX: an --lto- option of ld.lld">;
def thinlto_opt: J<"thinlto-">, MetaVarName<"<option>">,
  HelpText<"LE, LX: a --thinlto- option of ld.lld">;
def fat_lto_objects: F<"fat-lto-objects">,
  HelpText<"LE, LX: use the bitcode in the .llvm.lto section of objects">;

// NE output.
def alignment: J<"alignment=">, MetaVarName<"<bytes>">,
  HelpText<"NE: the file alignment of segments and resources, a power of 2 "
           "(default: the smallest that the file size allows)">;
def app_type: J<"app-type=">, MetaVarName<"[fullscreen,compatible,pm]">,
  HelpText<"NE: the kind of program: full screen only, a text program that "
           "runs in a window (default), or a Presentation Manager program">;
def description: J<"description=">, MetaVarName<"<text>">,
  HelpText<"NE: the first entry of the nonresident name table (default: the "
           "output file name)">;
def dll: F<"dll">, HelpText<"NE: make a DLL">;
def export: J<"export=">,
  MetaVarName<"<name>[.<ordinal>][=<symbol>][,resident][,private]">,
  HelpText<"NE: export a symbol">;
def heap: J<"heap=">, MetaVarName<"<size>">,
  HelpText<"NE: the size of the local heap in DGROUP">;
def import: J<"import=">,
  MetaVarName<"<symbol>=<module>[.<ordinal>|.<name>]">,
  HelpText<"NE: import a symbol from a DLL">;
def init_instance: F<"init-instance">,
  HelpText<"NE, LX: initialize a DLL for each process that uses it">;
def term_instance: F<"term-instance">,
  HelpText<"LX: end a DLL for each process that uses it">;
def module_name: J<"module-name=">, MetaVarName<"<name>">,
  HelpText<"NE: the module name (default: the output file name without its "
           "extension)">;
def multiple_data: F<"multiple-data">,
  HelpText<"NE: give a DLL a DGROUP for each process that uses it">;
def protmode: F<"protmode">,
  HelpText<"NE: the program runs in protected mode only">;
def resource: J<"resource=">, MetaVarName<"<file>">,
  HelpText<"NE: add the resources of a 16-bit .res file">;
def segment_flags: J<"segment-flags=">,
  MetaVarName<"[code,data,class=<name>,<segment>]:<attribute>,...">,
  HelpText<"NE: set the attributes of segments, as the segment directive of "
           "the Watcom linkers does">;
def stub: J<"stub=">, MetaVarName<"<file>">,
  HelpText<"NE: the DOS program at the start of the file (default: one that "
           "prints a message)">;
def windows_version: J<"windows-version=">, MetaVarName<"<major>.<minor>">,
  HelpText<"NE: the Windows version that the program expects (default 3.0)">;

def library: JoinedOrSeparate<["-"], "l">, MetaVarName<"<libName>">,
  HelpText<"Search for library <libName>">;
def library_path: JoinedOrSeparate<["-"], "L">, MetaVarName<"<dir>">,
  HelpText<"Add <dir> to the library search path">;

defm Map: Eq<"Map", "Write a map file">, MetaVarName<"<file>">;

def o: JoinedOrSeparate<["-"], "o">, MetaVarName<"<path>">,
  HelpText<"Path to the output file">;

defm print_gc_sections: B<"print-gc-sections",
  "List the removed code segments and COMDATs",
  "Do not list the removed code segments and COMDATs (default)">;

defm relax: B<"relax",
  "Make far calls and jumps to the same segment near (default)",
  "Keep far calls and jumps as they are">;

defm stack: Eq<"stack", "Make the stack segment at least this many bytes">,
  MetaVarName<"<size>">;

def verbose: F<"verbose">, HelpText<"Verbose mode">;
def version: F<"version">, HelpText<"Display the version number and exit">;
def v: Flag<["-"], "v">, HelpText<"Display the version number">;

// GNU ld options that make no difference here: all libraries are searched
// until no more symbols can be resolved, as DOS linkers do.
def start_group: F<"start-group">, HelpText<"Ignored">;
def end_group: F<"end-group">, HelpText<"Ignored">;
def: Flag<["-"], "(">, Alias<start_group>;
def: Flag<["-"], ")">, Alias<end_group>;
