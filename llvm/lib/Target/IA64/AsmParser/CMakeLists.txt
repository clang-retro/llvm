add_llvm_component_library(LLVMIA64AsmParser
  IA64AsmParser.cpp

  LINK_COMPONENTS
  MC
  MCParser
  IA64Desc
  IA64Info
  Support
  TargetParser

  ADD_TO_COMPONENT
  IA64
  )
