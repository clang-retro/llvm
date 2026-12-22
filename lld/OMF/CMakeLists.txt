set(LLVM_TARGET_DEFINITIONS Options.td)
llvm_tablegen(Options.inc -gen-opt-parser-defs)
add_public_tablegen_target(OMFOptionsTableGen)

add_lld_library(lldOMF
  Directives.cpp
  Driver.cpp
  InputFiles.cpp
  MapFile.cpp
  NEWriter.cpp
  SymbolTable.cpp
  Writer.cpp

  LINK_COMPONENTS
  BinaryFormat
  Object
  Option
  Support

  LINK_LIBS
  lldCommon

  DEPENDS
  OMFOptionsTableGen
  intrinsics_gen
  )
