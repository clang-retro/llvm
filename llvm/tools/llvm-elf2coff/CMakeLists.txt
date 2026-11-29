set(LLVM_LINK_COMPONENTS
  Object
  Support
  )

add_llvm_tool(llvm-elf2coff
  llvm-elf2coff.cpp
  )
