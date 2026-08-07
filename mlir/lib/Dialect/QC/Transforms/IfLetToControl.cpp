/*
 * Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
 * Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
 * All rights reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Licensed under the MIT License
 */

#include "mlir/Dialect/QC/IR/QCDialect.h"
#include "mlir/Dialect/QC/IR/QCOps.h"
#include "mlir/Dialect/QC/Transforms/Passes.h"

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/Support/LogicalResult.h>
#include <llvm/Support/raw_ostream.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/MemRef/IR/MemRef.h>
#include <mlir/Dialect/Utils/StaticValueUtils.h>
#include <mlir/IR/Builders.h>
#include <mlir/IR/BuiltinAttributes.h>
#include <mlir/IR/BuiltinTypes.h>
#include <mlir/IR/IRMapping.h>
#include <mlir/IR/MLIRContext.h>
#include <mlir/IR/PatternMatch.h>
#include <mlir/IR/Types.h>
#include <mlir/IR/ValueRange.h>
#include <mlir/Pass/PassManager.h>
#include <mlir/Rewrite/FrozenRewritePatternSet.h>
#include <mlir/Support/LLVM.h>
#include <mlir/Transforms/DialectConversion.h>
#include <mlir/Transforms/Passes.h>

#include <memory>
#include <optional>

namespace mlir::qc {

#define GEN_PASS_DEF_DISSOLVEIFLETPASS
#include "mlir/Dialect/QC/Transforms/Passes.h.inc"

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

struct QuantumTypeConverter : TypeConverter {
  explicit QuantumTypeConverter(MLIRContext* ctx) {
    addConversion([](Type type) { return type; });

    // QuantumType<N> -> N x QubitType
    addConversion([ctx](QuantumType type,
                        SmallVectorImpl<Type>& results) -> LogicalResult {
      results.append(type.getNumQubits(), QubitType::get(ctx));
      return success();
    });

    // Materializations
    addSourceMaterialization([](OpBuilder& builder, QuantumType type,
                                ValueRange inputs, Location loc) -> Value {
      return UnrealizedConversionCastOp::create(builder, loc, type, inputs)
          .getResult(0);
    });
    addTargetMaterialization([](OpBuilder& builder, TypeRange types,
                                ValueRange inputs,
                                Location loc) -> SmallVector<Value> {
      auto cast =
          UnrealizedConversionCastOp::create(builder, loc, types, inputs);
      return SmallVector<Value>(cast.getResults());
    });
  }
};

struct AllocOpConversion : OpConversionPattern<qc::AllocOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(qc::AllocOp op, OneToNOpAdaptor /*adaptor*/,
                  ConversionPatternRewriter& rewriter) const override {
    SmallVector<Type> resultTypes;
    if (failed(getTypeConverter()->convertType(op.getResult().getType(),
                                               resultTypes))) {
      return failure();
    }

    SmallVector<Value> newAllocs;
    for (Type _ : resultTypes) {
      newAllocs.push_back(qc::AllocOp::create(rewriter, op.getLoc()));
    }

    rewriter.replaceOpWithMultiple(op, {newAllocs});
    return success();
  }
};

struct HOpConversion : OpConversionPattern<qc::HOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(qc::HOp op, OneToNOpAdaptor adaptor,
                  ConversionPatternRewriter& rewriter) const override {
    for (Value qubit : adaptor.getQubitIn()) {
      qc::HOp::create(rewriter, op.getLoc(), qubit);
    }
    rewriter.eraseOp(op);
    return success();
  }
};

struct DeallocOpConversion : OpConversionPattern<qc::DeallocOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(qc::DeallocOp op, OneToNOpAdaptor adaptor,
                  ConversionPatternRewriter& rewriter) const override {
    for (Value qubit : adaptor.getQubit()) {
      qc::DeallocOp::create(rewriter, op.getLoc(), qubit);
    }
    rewriter.eraseOp(op);
    return success();
  }
};

struct KernelOpConversion : OpConversionPattern<qc::KernelOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(qc::KernelOp op, KernelOpAdaptor /*adaptor*/,
                  ConversionPatternRewriter& rewriter) const override {
    const auto* converter = getTypeConverter();
    auto& block = op.getBody().front();

    TypeConverter::SignatureConversion sigConv(block.getNumArguments());
    if (failed(converter->convertSignatureArgs(block.getArgumentTypes(),
                                               sigConv))) {
      llvm::report_fatal_error("kernel signature failed to convert");
    }
    rewriter.applySignatureConversion(&block, sigConv, converter);

    auto newType =
        FunctionType::get(op.getContext(), sigConv.getConvertedTypes(), {});
    rewriter.modifyOpInPlace(
        op, [&]() { op.setFunctionTypeAttr(TypeAttr::get(newType)); });

    return success();
  }
};

namespace kernel::detail {
std::unique_ptr<Region> cloneKernelBody(ConversionPatternRewriter& rewriter,
                                        qc::KernelOp kernel) {
  auto body = std::make_unique<Region>();
  IRMapping mapping;
  kernel.getBody().cloneInto(body.get(), mapping);

  rewriter.eraseOp(body->front().getTerminator());
  return body;
}

DenseMap<KernelOp, SmallVector<KernelOp>>
buildKernelDependencyGraph(ModuleOp module) {
  DenseMap<KernelOp, SmallVector<KernelOp>> deps;
  SymbolTableCollection symTable;

  module.walk([&](KernelOp kernel) {
    auto& edges = deps[kernel]; // ensure an entry exists even with no deps
    kernel.walk([&](IfLetOp ifLet) {
      if (auto kernelAttr = ifLet.getBasisAttr()) {
        auto callee =
            symTable.lookupNearestSymbolFrom<KernelOp>(ifLet, kernelAttr);
        if (callee) {
          edges.push_back(callee);
        }
      }
    });
  });
  return deps;
}

void postOrderVisit(KernelOp kernel,
                    const DenseMap<KernelOp, SmallVector<KernelOp>>& deps,
                    DenseSet<KernelOp>& visited,
                    SmallVectorImpl<KernelOp>& order) {
  if (!visited.insert(kernel).second) {
    return;
  }
  for (KernelOp dep : deps.lookup(kernel)) {
    postOrderVisit(dep, deps, visited, order);
  }
  order.push_back(kernel);
}

SmallVector<KernelOp> computeKernelPostOrder(ModuleOp module) {
  auto deps = buildKernelDependencyGraph(module);
  DenseSet<KernelOp> visited;
  SmallVector<KernelOp> order;
  for (auto& [kernel, _] : deps) {
    postOrderVisit(kernel, deps, visited, order);
  }
  return order;
}

} // namespace kernel::detail

struct IfLetToCtl : OpConversionPattern<qc::IfLetOp> {
  using OpConversionPattern::OpConversionPattern;
  LogicalResult
  matchAndRewrite(qc::IfLetOp op, OneToNOpAdaptor adaptor,
                  ConversionPatternRewriter& rewriter) const override {

    ImplicitLocOpBuilder builder(op.getLoc(), rewriter);

    ValueRange controls = adaptor.getControlReg();
    std::optional<KernelOp> kernel = std::nullopt;

    // if basis(kernel) is defined find it in the nearest symbol table
    if (auto basis = op.getBasisAttr(); basis) {
      kernel = SymbolTable::lookupNearestSymbolFrom<qc::KernelOp>(
          op, op.getBasisAttr());
      if (!kernel) {
        return rewriter.notifyMatchFailure(op, "kernel symbol not found");
      }
    }

    // Inline optional kernel before the control ops
    if (kernel) {
      auto kernelBody =
          kernel::detail::cloneKernelBody(rewriter, kernel.value());
      rewriter.inlineBlockBefore(&kernelBody->front(), op, controls);
    }

    // For each pattern-target-region thruple create the corresponding CtrlOp
    for (auto [targets, pattern, region] : llvm::zip(
             adaptor.getTargetRegs(), adaptor.getPatterns(), op.getRegions())) {

      auto intPattern = llvm::dyn_cast<IntegerAttr>(pattern);
      if (!intPattern) {
        return rewriter.notifyMatchFailure(op, "pattern is not an IntegerAttr");
      }

      // create a mask of X-X gates around the controls corresponding to '0'
      // valued bits of the pattern
      llvm::SmallBitVector mask = makeMask(intPattern.getValue());
      applyMask(builder, mask, controls);

      // Convert the target and block signatures, then transfer ownership from
      // IfLetOp to CtrlOp
      SmallVector<Value> flatTargets;
      for (ValueRange group : targets) { // targets: ArrayRef<ValueRange>
        flatTargets.append(group.begin(), group.end());
      }
      auto newOp = CtrlOp::create(builder, controls, flatTargets);
      TypeConverter::SignatureConversion sigConv(region.getNumArguments());
      if (failed(getTypeConverter()->convertSignatureArgs(
              region.getArgumentTypes(), sigConv))) {
        return failure();
      }
      rewriter.applySignatureConversion(&region.front(), sigConv,
                                        getTypeConverter());
      newOp.getBodyRegion().takeBody(region);

      // The conjugate pair to the arlier mask of X gates around the controls
      applyMask(builder, mask, controls);
    }

    // inline inverted optional kernel after the control ops
    if (kernel) {
      auto kernelBody =
          kernel::detail::cloneKernelBody(rewriter, kernel.value());
      qc::InvOp::create(builder, controls, [&](ValueRange invArgs) {
        rewriter.inlineBlockBefore(&kernelBody->front(),
                                   builder.getInsertionBlock(),
                                   builder.getInsertionPoint(), invArgs);
      });
    }

    rewriter.eraseOp(op);
    return success();
  }
};

struct DissolveIfLetPass final
    : impl::DissolveIfLetPassBase<DissolveIfLetPass> {
protected:
  void runOnOperation() override {
    MLIRContext* ctx = &getContext();
    auto module = getOperation();

    ConversionTarget target(*ctx);
    RewritePatternSet patterns(ctx);
    auto converter = QuantumTypeConverter(ctx);

    target.addIllegalOp<IfLetOp>();
    target.addDynamicallyLegalOp<KernelOp>([&](KernelOp op) {
      return converter.isSignatureLegal(op.getFunctionType());
    });
    target.markUnknownOpDynamicallyLegal(
        [&](Operation* op) { return converter.isLegal(op); });

    patterns.add<IfLetToCtl, AllocOpConversion, HOpConversion,
                 DeallocOpConversion, KernelOpConversion>(converter, ctx);
    FrozenRewritePatternSet constPatterns = std::move(patterns);

    // Kernels lowered in postorder of their call dependency graph to avoid
    // inlining unconverted types
    for (KernelOp kernel : kernel::detail::computeKernelPostOrder(module)) {
      if (failed(applyPartialConversion(kernel, target, constPatterns))) {
        kernel.emitError("failed to lower kernel");
        signalPassFailure();
        return;
      }
    }
    // finally lower the module itself (the root of the call tree)
    if (failed(applyPartialConversion(module, target, constPatterns))) {
      module.emitError("failed to lower module");
      signalPassFailure();
      return;
    }

    // Removal of dead kernels (should delete all kernels since no externals
    // are supported yet)
    // OpPassManager cleanup("builtin.module");
    // cleanup.addPass(createSymbolDCEPass());
    // if (failed(runPipeline(cleanup, module))) {
    //   signalPassFailure();
    // }
  }
};
} // namespace
} // namespace mlir::qc
