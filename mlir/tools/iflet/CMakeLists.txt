# Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
# Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
# All rights reserved.
#
# SPDX-License-Identifier: MIT
#
# Licensed under the MIT License

# Build the compiler driver executable
add_mlir_tool(qif-opt qif-opt.cpp DEPENDS MLIRQCTransforms SUPPORT_PLUGINS)
target_link_libraries(
  qif-opt
  PRIVATE MLIRQCDialect
          MLIRPass
          MLIRTransforms
          MLIRTransformUtils
          MLIRQCTransforms
          MLIRParser
          MLIRSupport
          MLIROptLib
          MQT::MLIRSupport)

mqt_mlir_target_use_project_options(qif-opt)
llvm_update_compile_flags(qif-opt)
mlir_check_all_link_libraries(qif-opt)
export_executable_symbols_for_plugins(qif-opt)
