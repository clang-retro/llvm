set(LLVM_TARGET_DEFINITIONS Options.td)
llvm_tablegen(Options.inc -gen-opt-parser-defs)
add_public_tablegen_target(OMFOptionsTableGen)

add_lld_library(lldOMF
  Directives.cpp
  Driver.cpp
  ExeFile.cpp
  InputFiles.cpp
  LXImage.cpp
  LXWriter.cpp
  MapFile.cpp
  NEWriter.cpp
  SymbolTable.cpp
  VxDWriter.cpp
  Writer.cpp

  LINK_COMPONENTS
  BinaryFormat
  Object
  Option
  Support
  TargetParser

  LINK_LIBS
  lldCommon
  lldCOFF
  lldELF

  DEPENDS
  OMFOptionsTableGen
  intrinsics_gen
  )
