add_llvm_component_library(LLVMAlphaDesc
  AlphaAsmBackend.cpp
  AlphaInstPrinter.cpp
  AlphaMCAsmInfo.cpp
  AlphaMCCodeEmitter.cpp
  AlphaMCTargetDesc.cpp
  AlphaWinCOFFObjectWriter.cpp

  LINK_COMPONENTS
  AlphaInfo
  MC
  Support
  TargetParser

  ADD_TO_COMPONENT
  Alpha
  )
