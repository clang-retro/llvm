add_llvm_component_library(LLVMSuperHDesc
  SuperHAsmBackend.cpp
  SuperHELFObjectWriter.cpp
  SuperHInstPrinter.cpp
  SuperHMCAsmInfo.cpp
  SuperHMCCodeEmitter.cpp
  SuperHMCTargetDesc.cpp

  LINK_COMPONENTS
  MC
  SuperHInfo
  Support
  TargetParser

  ADD_TO_COMPONENT
  SuperH
  )
