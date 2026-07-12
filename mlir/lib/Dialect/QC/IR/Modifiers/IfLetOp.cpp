/*
 * Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
 * Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
 * All rights reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Licensed under the MIT License
 */

#include "llvm/ADT/SmallVector.h"
#include "mlir/Dialect/QC/IR/QCDialect.h"
#include "mlir/Dialect/QC/IR/QCInterfaces.h"
#include "mlir/Dialect/QC/IR/QCOps.h"
#include "mlir/Dialect/Utils/Utils.h"
#include "mlir/IR/Builders.h"

#include <llvm/ADT/STLExtras.h>
#include <mlir/Dialect/MemRef/IR/MemRef.h>
#include <mlir/IR/Attributes.h>
#include <mlir/IR/BuiltinAttributes.h>
#include <mlir/IR/BuiltinTypes.h>
#include <mlir/IR/ValueRange.h>
#include <mlir/Support/LLVM.h>

using namespace mlir;
using namespace mlir::qc;

namespace {
constexpr int32_t K_DEFAULT_PATTERN_SENTINEL =
    std::numeric_limits<int32_t>::min();
} // namespace

size_t IfLetOp::getNumBodyUnitaries() {
  return utils::getNumBodyUnitaries<UnitaryOpInterface>(*getBody());
}

UnitaryOpInterface IfLetOp::getBodyUnitary(const size_t i) {
  return utils::getBodyUnitary<UnitaryOpInterface>(*getBody(), i);
}

void IfLetOp::build(OpBuilder& odsBuilder, OperationState& odsState,
                    Value controlReg, ArrayRef<ValueRange> targetRegs,
                    ArrayAttr patterns,
                    ArrayRef<function_ref<void(ValueRange)>> bodies) {
  build(odsBuilder, odsState, controlReg, targetRegs, patterns,
        patterns.size());

  for (auto [patternTargets, body] : llvm::zip(targetRegs, bodies)) {
    Region* region = odsState.addRegion();
    auto& block = region->emplaceBlock();

    for (Value v : patternTargets) {
      block.addArgument(v.getType(), odsState.location);
    }

    const OpBuilder::InsertionGuard guard(odsBuilder);
    odsBuilder.setInsertionPointToStart(&block);
    body(block.getArguments());
    YieldOp::create(odsBuilder, odsState.location);
  }
}

LogicalResult IfLetOp::verify() {
  if (llvm::any_of(getRegions(), [](Region& region) {
        return llvm::any_of(region.getOps(), [](Operation& op) {
          return !isa<UnitaryOpInterface>(op) ||
                 isa<memref::LoadOp, memref::StoreOp>(op);
        });
      })) {
    return emitOpError("bodies must not contain non-unitary quantum operations "
                       "or modify a quantum register");
  }

  SmallPtrSet<Attribute, 4> uniquePatterns;
  for (const auto& pattern : getPatterns()) {
    if (!uniquePatterns.insert(pattern).second) {
      return emitOpError("duplicate pattern found");
    }
  }
  llvm::accumulate(getTargetRegs(), 0, [](size_t outerAcc, OperandRange inner) {
    return outerAcc + llvm::accumulate(inner, 0, [](size_t innerAcc, Value v) {
             return innerAcc + cast<MemRefType>(v.getType()).getNumElements();
           });
  });

  return success();
}

// TODO
void IfLetOp::getCanonicalizationPatterns(RewritePatternSet& results,
                                          MLIRContext* context) {}
