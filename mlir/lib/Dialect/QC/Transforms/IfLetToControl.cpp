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

#include <llvm/ADT/APInt.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallBitVector.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/TypeSwitch.h>
#include <llvm/Support/Casting.h>
#include <llvm/Support/LogicalResult.h>
#include <llvm/Support/raw_ostream.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/Func/Transforms/FuncConversions.h>
#include <mlir/Dialect/MemRef/IR/MemRef.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
#include <mlir/IR/Attributes.h>
#include <mlir/IR/Builders.h>
#include <mlir/IR/BuiltinAttributes.h>
#include <mlir/IR/BuiltinTypeInterfaces.h>
#include <mlir/IR/BuiltinTypes.h>
#include <mlir/IR/MLIRContext.h>
#include <mlir/IR/OpImplementation.h>
#include <mlir/IR/Operation.h>
#include <mlir/IR/OperationSupport.h>
#include <mlir/IR/PatternMatch.h>
#include <mlir/IR/Region.h>
#include <mlir/IR/TypeRange.h>
#include <mlir/IR/Types.h>
#include <mlir/IR/Value.h>
#include <mlir/IR/ValueRange.h>
#include <mlir/Support/LLVM.h>
#include <mlir/Support/LogicalResult.h>
#include <mlir/Transforms/DialectConversion.h>

#include <cassert>

// The following headers are needed for some template instantiations.
// IWYU pragma: begin_keep
#include <mlir/IR/DialectImplementation.h>

#include <memory>
#include <utility>

namespace mlir::qc {

#define GEN_PASS_DEF_IFLETTOQC
#include "mlir/Conversion/QCToQCO/QCToQCO.h.inc"

static void applyMask(ImplicitLocOpBuilder& builder, llvm::SmallBitVector& mask,
                      ValueRange controls) {
  for (auto [idx, qubit] : llvm::enumerate(controls)) {
    if (!mask.test(idx)) {
      XOp::create(builder, qubit);
    }
  }
}

static llvm::SmallBitVector makeMask(const APInt& value) {
  llvm::SmallBitVector mask = llvm::SmallBitVector(value.getBitWidth());
  for (unsigned i = 0; i < value.getBitWidth(); ++i) {
    if (value[i]) {
      mask.set(i);
    }
  }
  return mask;
}
namespace {
struct IfLetToCtl : OpConversionPattern<qc::IfLetOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(qc::IfLetOp op, OpAdaptor adaptor,
                  ConversionPatternRewriter& rewriter) const override {
    ImplicitLocOpBuilder builder(op.getLoc(), rewriter);

    Value convertedControl = adaptor.getControlReg();
    SmallVector<Value> controls;
    if (auto castOp =
            convertedControl.getDefiningOp<UnrealizedConversionCastOp>()) {
      controls.append(castOp.getInputs().begin(), castOp.getInputs().end());
    } else {
      controls.push_back(convertedControl);
    }

    for (auto [targets, pattern, region] : llvm::zip(
             adaptor.getTargetRegs(), adaptor.getPatterns(), op.getRegions())) {

      auto intPattern = llvm::dyn_cast<IntegerAttr>(pattern);
      if (!intPattern) {
        return rewriter.notifyMatchFailure(op,
                                           "pattern must be an IntegerAttr");
      }
      llvm::SmallBitVector mask = makeMask(intPattern.getValue());

      applyMask(builder, mask, controls);
      auto newOp = CtrlOp::create(builder, controls, targets);

      TypeConverter::SignatureConversion sigConv(region.getNumArguments());
      if (failed(getTypeConverter()->convertSignatureArgs(
              region.getArgumentTypes(), sigConv))) {
        return failure();
      }
      rewriter.applySignatureConversion(&region.front(), sigConv,
                                        getTypeConverter());

      newOp.getBodyRegion().takeBody(region);
      applyMask(builder, mask, controls);
    }

    rewriter.eraseOp(op);
    return success();
  }
};

struct DissolveIfLetPass final
    : impl::ShrinkQubitRegistersPassBase<ShrinkQubitRegistersPass> {
protected:
  void runOnOperation() override {}
};
} // namespace
} // namespace mlir::qc
