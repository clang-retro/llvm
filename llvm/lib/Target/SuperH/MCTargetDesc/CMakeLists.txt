add_llvm_component_library(LLVMSuperHDesc
  SuperHAsmBackend.cpp
  SuperHDSPCodec.cpp
  SuperHELFStreamer.cpp
  SuperHELFObjectWriter.cpp
  SuperHInstPrinter.cpp
  SuperHMCAsmInfo.cpp
  SuperHMCCodeEmitter.cpp
  SuperHMCTargetDesc.cpp
  SuperHWinCOFFObjectWriter.cpp
  SuperHWinCOFFStreamer.cpp

  LINK_COMPONENTS
  MC
  SuperHInfo
  Support
  TargetParser

  ADD_TO_COMPONENT
  SuperH
  )
