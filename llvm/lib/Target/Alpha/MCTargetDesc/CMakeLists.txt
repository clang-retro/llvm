add_llvm_component_library(LLVMAlphaDesc
  AlphaMCTargetDesc.cpp

  LINK_COMPONENTS
  MC
  Support

  ADD_TO_COMPONENT
  Alpha
  )
