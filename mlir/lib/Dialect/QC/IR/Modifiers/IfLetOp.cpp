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
#include <llvm/Support/raw_ostream.h>
#include <mlir/Dialect/MemRef/IR/MemRef.h>
#include <mlir/IR/Attributes.h>
#include <mlir/IR/BuiltinAttributes.h>
#include <mlir/IR/BuiltinTypes.h>
#include <mlir/IR/ValueRange.h>
#include <mlir/Support/LLVM.h>

#include <optional>

using namespace mlir;
using namespace mlir::qc;

namespace {
constexpr int32_t K_DEFAULT_PATTERN_SENTINEL =
    std::numeric_limits<int32_t>::min();
} // namespace

// need fixing for multi regions
size_t IfLetOp::getNumBodyUnitaries() {
  return utils::getNumBodyUnitaries<UnitaryOpInterface>(*getBody());
}

// need fixing for multi regions
UnitaryOpInterface IfLetOp::getBodyUnitary(const size_t i) {
  return utils::getBodyUnitary<UnitaryOpInterface>(*getBody(), i);
}

void IfLetOp::build(OpBuilder& odsBuilder, OperationState& odsState,
                    Value controlReg, ArrayRef<ValueRange> targetRegs,
                    ArrayAttr patterns,
                    ArrayRef<function_ref<void(ValueRange)>> bodies,
                    std::optional<FlatSymbolRefAttr> basis = std::nullopt) {

  odsState.addOperands(controlReg);

  odsState.addAttribute("patterns", patterns);
  if (basis) {
    odsState.addAttribute("basis", *basis);
  }

  SmallVector<int32_t> segmentSizes;
  segmentSizes.reserve(targetRegs.size());

  for (auto [patternTargets, body] : llvm::zip(targetRegs, bodies)) {
    Region* region = odsState.addRegion();
    auto& block = region->emplaceBlock();

    segmentSizes.push_back(static_cast<int32_t>(patternTargets.size()));
    odsState.addOperands(patternTargets);

    for (Value v : patternTargets) {
      block.addArgument(v.getType(), odsState.location);
    }

    const OpBuilder::InsertionGuard guard(odsBuilder);
    odsBuilder.setInsertionPointToStart(&block);
    body(block.getArguments());
    YieldOp::create(odsBuilder, odsState.location);
  }

  odsState.addAttribute("targetSegmentSizes",
                        odsBuilder.getDenseI32ArrayAttr(segmentSizes));
}

LogicalResult IfLetOp::verify() {
  if (llvm::any_of(getRegions(), [](Region& region) {
        return llvm::any_of(region.getOps(), [](Operation& op) {
          return isa<AllocOp, DeallocOp, MeasureOp, ResetOp, memref::LoadOp,
                     memref::StoreOp>(op);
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

  return success();
}

// TODO
void IfLetOp::getCanonicalizationPatterns(RewritePatternSet& results,
                                          MLIRContext* context) {}
