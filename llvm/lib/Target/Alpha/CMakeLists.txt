add_llvm_component_group(Alpha)

# The Alpha target for Windows NT 3.1 to 4.0 (and Windows 2000 betas) on DEC
# Alpha. This first part has only the target registration: llc lists the
# target, but it cannot make code yet. The MC layer and the code generator
# come next.

add_llvm_target(AlphaCodeGen
  AlphaTargetMachine.cpp

  LINK_COMPONENTS
  Support

  ADD_TO_COMPONENT
  Alpha
  )

add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
