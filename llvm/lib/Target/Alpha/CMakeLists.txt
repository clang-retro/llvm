add_llvm_component_group(Alpha)

# The Alpha target for Windows NT 3.1 to 4.0 on DEC Alpha. It has the MC
# layer (assembler, disassembler and COFF writer). The code generator comes
# next.

set(LLVM_TARGET_DEFINITIONS Alpha.td)

llvm_tablegen(AlphaGenAsmMatcher.inc -gen-asm-matcher)
llvm_tablegen(AlphaGenAsmWriter.inc -gen-asm-writer)
llvm_tablegen(AlphaGenDisassemblerTables.inc -gen-disassembler)
llvm_tablegen(AlphaGenInstrInfo.inc -gen-instr-info)
llvm_tablegen(AlphaGenMCCodeEmitter.inc -gen-emitter)
llvm_tablegen(AlphaGenRegisterInfo.inc -gen-register-info)
llvm_tablegen(AlphaGenSubtargetInfo.inc -gen-subtarget)

add_public_tablegen_target(AlphaCommonTableGen)

add_llvm_target(AlphaCodeGen
  AlphaTargetMachine.cpp

  LINK_COMPONENTS
  Support

  ADD_TO_COMPONENT
  Alpha
  )

add_subdirectory(AsmParser)
add_subdirectory(Disassembler)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
