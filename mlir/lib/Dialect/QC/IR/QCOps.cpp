/*
 * Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
 * Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
 * All rights reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Licensed under the MIT License
 */

#include "mlir/Dialect/QC/IR/QCOps.h"

#include "mlir/Dialect/QC/IR/QCDialect.h" // IWYU pragma: associated
#include "mlir/Dialect/Utils/Utils.h"

#include <llvm/ADT/SmallVector.h>
#include <llvm/Support/LogicalResult.h>
#include <mlir/IR/Attributes.h>
#include <mlir/IR/BuiltinTypes.h>
#include <mlir/IR/OpImplementation.h>
#include <mlir/IR/Operation.h>
#include <mlir/IR/OperationSupport.h>
#include <mlir/IR/Region.h>
#include <mlir/IR/TypeRange.h>
#include <mlir/IR/ValueRange.h>
#include <mlir/Support/LLVM.h>

// The following headers are needed for some template instantiations.
// IWYU pragma: begin_keep
#include <llvm/ADT/TypeSwitch.h>
#include <mlir/IR/DialectImplementation.h>

#include <cstdint>
#include <memory>
// IWYU pragma: end_keep

using namespace mlir;
using namespace mlir::qc;

static ParseResult
parseTargetAliasing(OpAsmParser& parser, Region& region,
                    SmallVectorImpl<OpAsmParser::UnresolvedOperand>& operands) {
  return utils::parseTargetAliasing<QubitType>(parser, region, operands);
}

static void printTargetAliasing(OpAsmPrinter& printer, Operation* /*op*/,
                                Region& region, OperandRange targetsIn) {
  utils::printTargetAliasing(printer, region, targetsIn);
}

static ParseResult parsePatternTargetAliasing(
    OpAsmParser& parser, SmallVectorImpl<std::unique_ptr<Region>>& regions,
    ArrayAttr& patternsAttr,
    SmallVectorImpl<SmallVector<OpAsmParser::UnresolvedOperand>>& operands,
    SmallVectorImpl<SmallVector<Type>>& operandTypes) {
  return utils::parsePatternTargetAliasing<QubitType>(
      parser, regions, patternsAttr, operands, operandTypes);
}

static void printPatternTargetAliasing(OpAsmPrinter& printer, Operation* /*op*/,
                                       RegionRange regions, ArrayAttr patterns,
                                       OperandRangeRange targetsIn,
                                       TypeRangeRange targetTypes) {
  utils::printPatternTargetAliasing(printer, regions, patterns, targetsIn,
                                    targetTypes);
}

//===----------------------------------------------------------------------===//
// Dialect
//===----------------------------------------------------------------------===//

#include "mlir/Dialect/QC/IR/QCOpsDialect.cpp.inc"

void QCDialect::initialize() {
  // NOLINTNEXTLINE(clang-analyzer-core.StackAddressEscape)
  addTypes<
#define GET_TYPEDEF_LIST
#include "mlir/Dialect/QC/IR/QCOpsTypes.cpp.inc"

      >();

  addOperations<
#define GET_OP_LIST
#include "mlir/Dialect/QC/IR/QCOps.cpp.inc"

      >();
}

//===----------------------------------------------------------------------===//
// Types
//===----------------------------------------------------------------------===//

#define GET_TYPEDEF_CLASSES
#include "mlir/Dialect/QC/IR/QCOpsTypes.cpp.inc"

//===----------------------------------------------------------------------===//
// Interfaces
//===----------------------------------------------------------------------===//

#include "mlir/Dialect/QC/IR/QCInterfaces.cpp.inc"

//===----------------------------------------------------------------------===//
// Operations
//===----------------------------------------------------------------------===//

#define GET_OP_CLASSES
#include "mlir/Dialect/QC/IR/QCOps.cpp.inc"
