add_llvm_component_library(LLVMPowerPCDesc
  PPCAsmBackend.cpp
  PPCInstPrinter.cpp
  PPCMCTargetDesc.cpp
  PPCMCAsmInfo.cpp
  PPCMCCodeEmitter.cpp
  PPCPredicates.cpp
  PPCELFObjectWriter.cpp
  PPCMachObjectWriter.cpp
  PPCXCOFFObjectWriter.cpp
  PPCWinCOFFObjectWriter.cpp
  PPCWinCOFFStreamer.cpp
  PPCELFStreamer.cpp
  PPCXCOFFStreamer.cpp

  LINK_COMPONENTS
  BinaryFormat
  CodeGenTypes
  MC
  Option
  PowerPCInfo
  Support
  TargetParser

  ADD_TO_COMPONENT
  PowerPC
  )
