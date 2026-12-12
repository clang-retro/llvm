set(LLVM_LINK_COMPONENTS
  Object
  Support
  )

add_llvm_tool(llvm-elf2os9
  llvm-elf2os9.cpp
  )
