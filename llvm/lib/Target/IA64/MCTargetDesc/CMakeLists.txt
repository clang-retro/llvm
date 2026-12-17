add_llvm_component_library(LLVMIA64Desc
  IA64AsmBackend.cpp
  IA64AsmTable.cpp
  IA64Bundle.cpp
  IA64DepCheck.cpp
  IA64ELFObjectWriter.cpp
  IA64ELFStreamer.cpp
  IA64InstPrinter.cpp
  IA64MCCodeEmitter.cpp
  IA64MCAsmInfo.cpp
  IA64MCTargetDesc.cpp
  IA64TargetStreamer.cpp
  IA64UnwindInfo.cpp

  LINK_COMPONENTS
  MC
  IA64Info
  Support
  TargetParser

  ADD_TO_COMPONENT
  IA64
  )
