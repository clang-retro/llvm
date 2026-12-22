include "llvm/Option/OptParser.td"

// The options of omf-ld, the OMF linker for 16-bit DOS programs. They follow
// the GNU ld spelling, as the other lld linkers do.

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

defm allow_multiple_definition: B<"allow-multiple-definition",
  "Allow multiple definitions: the first one is used",
  "Do not allow multiple definitions (default)">;

defm entry: Eq<"entry", "Use the symbol as the start address of the program">,
  MetaVarName<"<symbol>">;
def: Separate<["-"], "e">, Alias<entry>, HelpText<"Alias for --entry">;

def error_limit: J<"error-limit=">,
  HelpText<"Maximum number of errors to emit before stopping (0 = no limit)">;

def format_eq: J<"format=">, MetaVarName<"[exe,com]">,
  HelpText<"Output format: an MZ executable (exe, the default) or a .COM "
           "program (com)">;

defm gc_sections: B<"gc-sections",
  "Remove unused code segments and COMDATs",
  "Keep unused code segments and COMDATs (default)">;

def help: F<"help">, HelpText<"Print option help">;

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
