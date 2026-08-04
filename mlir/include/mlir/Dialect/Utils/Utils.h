/*
 * Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
 * Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
 * All rights reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Licensed under the MIT License
 */

#pragma once

#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/iterator_range.h>
#include <llvm/Support/ErrorHandling.h>
#include <llvm/Support/LogicalResult.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/IR/Block.h>
#include <mlir/IR/Builders.h>
#include <mlir/IR/BuiltinTypes.h>
#include <mlir/IR/Location.h>
#include <mlir/IR/OpImplementation.h>
#include <mlir/IR/PatternMatch.h>
#include <mlir/IR/TypeRange.h>
#include <mlir/IR/Value.h>

#include <cassert>
#include <cstddef>
#include <iterator>
#include <variant>

namespace mlir::utils {

/// Default absolute tolerance for MLIR dialect numerics (angle wrapping,
/// phase-zero checks).
constexpr auto TOLERANCE = 1e-15;

inline Value constantFromScalar(OpBuilder& builder, Location loc, double v) {
  return arith::ConstantOp::create(builder, loc, builder.getF64FloatAttr(v));
}

inline Value constantFromScalar(OpBuilder& builder, Location loc, int64_t v) {
  return arith::ConstantOp::create(builder, loc, builder.getIndexAttr(v));
}

inline Value constantFromScalar(OpBuilder& builder, Location loc, bool v) {
  return arith::ConstantOp::create(builder, loc, builder.getBoolAttr(v));
}

/**
 * @brief Convert a variant parameter (T or Value) to a Value.
 *
 * @param builder The operation builder.
 * @param loc The location of the operation.
 * @param parameter The parameter as a variant (T or Value).
 * @return Value The parameter as a Value.
 */
template <typename T>
[[nodiscard]] Value variantToValue(OpBuilder& builder, Location loc,
                                   const std::variant<T, Value>& parameter) {
  if (std::holds_alternative<Value>(parameter)) {
    return std::get<Value>(parameter);
  }
  return constantFromScalar(builder, loc, std::get<T>(parameter));
}

/**
 * @brief Try to convert a mlir::Value to a standard C++ double
 *
 * @details
 * Resolving the mlir::Value will only work if it is a static value, so a value
 * defined via a "arith.constant" operation. It must also be of type
 * float or integer.
 */
[[nodiscard]] inline std::optional<double> valueToDouble(Value value) {
  auto constantOp = value.getDefiningOp<arith::ConstantOp>();
  if (!constantOp) {
    return std::nullopt;
  }
  if (auto floatAttr = dyn_cast<FloatAttr>(constantOp.getValue())) {
    return floatAttr.getValueAsDouble();
  }
  if (auto intAttr = dyn_cast<IntegerAttr>(constantOp.getValue())) {
    if (intAttr.getType().isUnsignedInteger()) {
      return static_cast<double>(intAttr.getValue().getZExtValue());
    }
    // interpret both signed+signless as signed integers
    return static_cast<double>(intAttr.getValue().getSExtValue());
  }
  return std::nullopt;
}

/**
 * @brief Parse a list of aliased qubits.
 *
 * @details
 * The modifier operations use aliased qubits inside of their region. This
 * function resolves the relationship between the block arguments and the qubit
 * operands. In the example below, the block argument `%a0` aliases the operand
 * `%q1`.
 *
 * ```mlir
 * qc.ctrl(%q0) targets(%a0 = %q1) {
 *   qc.x %a0 : !qc.qubit
 * } : !qc.qubit
 * ```
 */
template <typename QubitType>
ParseResult
parseTargetAliasing(OpAsmParser& parser, Region& region,
                    SmallVectorImpl<OpAsmParser::UnresolvedOperand>& operands,
                    SmallVectorImpl<Type>* operandTypes = nullptr) {

  SmallVector<OpAsmParser::Argument> blockArgs;
  if (parser.parseAssignmentList(blockArgs, operands)) {
    return failure();
  }

  SmallVector<Type> defaultOperandTypes(operands.size(),
                                        QubitType::get(parser.getContext()));

  if (operandTypes && operands.size()) {
    if (parser.parseColonTypeList(*operandTypes)) {
      return failure();
    }
  } else {
    operandTypes = &defaultOperandTypes;
  }

  for (auto [blockArg, type] : llvm::zip(blockArgs, *operandTypes)) {
    blockArg.type = type;
  }

  if (parser.parseRegion(region, blockArgs)) {
    return failure();
  }

  return success();
}

/**
 * @brief Print a list of aliased qubits.
 *
 * @details
 * The modifier operations use aliased qubits inside of their region. This
 * function prints a representation of the relationship between the block
 * arguments and the qubit operands. In the example below, the block argument
 * `%a0` aliases the operand `%q1`.
 *
 * ```mlir
 * qc.ctrl(%q0) targets(%a0 = %q1) {
 *   qc.x %a0 : !qc.qubit
 * } : !qc.qubit
 * ```
 */
inline void printTargetAliasing(OpAsmPrinter& printer, Region& region,
                                OperandRange targetsIn, TypeRange types = {}) {
  printer << "(";
  if (region.empty()) {
    printer << ") ";
    printer.printRegion(region, false);
    return;
  }
  auto& entryBlock = region.front();

  const auto numTargets = targetsIn.size();
  for (unsigned i = 0; i < numTargets; ++i) {
    if (i > 0) {
      printer << ", ";
    }
    printer.printOperand(entryBlock.getArgument(i));
    printer << " = ";
    printer.printOperand(targetsIn[i]);
  }
  printer << ") ";

  if (!types.empty()) {
    printer << ": " << types << " ";
  }

  printer.printRegion(region, false);
}

[[nodiscard]]
inline ParseResult parsePattern(OpAsmParser& parser, Attribute& pattern) {
  // 1. Parse the opening parenthesis
  if (parser.parseLParen()) {
    return failure();
  }
  if (parser.parseAttribute(pattern,
                            IntegerType::get(parser.getContext(), 32))) {
    return failure();
  }
  if (parser.parseRParen()) {
    return failure();
  }
  return success();
}

inline void printPattern(OpAsmPrinter& printer, Attribute pattern) {
  printer << "(";
  printer.printAttributeWithoutType(pattern);
  printer << ")";
}

/**
 * @brief Parse a pattern with associated targets.
 *
 * @details
 * The ifLet op uses a variadic number of patterns matched with aliased target
 * regions
 *
 * ```mlir
 * qc.ifLet(%q0 : !qc.quantum<int32>) []
 * pattern (21) targets(%a0 = %q1) {
 *   qc.x %a0 : !qc.qubit
 * }
 * pattern (23) targets(%a0 = %q1, %a1 = %q2) {
 *    qc.x %a0 : !qc.qubit
 *   qc.h %a1 : !qc.qubit
 * } : !qc.qubit, !qc.qubit
 * ```
 */
template <typename QubitType>
ParseResult parsePatternTargetAliasing(
    OpAsmParser& parser, SmallVectorImpl<std::unique_ptr<Region>>& regions,
    ArrayAttr& patternsAttr,
    SmallVectorImpl<SmallVector<OpAsmParser::UnresolvedOperand>>& operands,
    SmallVectorImpl<SmallVector<Type>>& operandTypes) {
  SmallVector<Attribute> patterns;

  if (parser.parseKeyword("pattern")) {
    return failure();
  }
  do {
    patterns.emplace_back();
    auto region = std::make_unique<Region>();
    SmallVector<OpAsmParser::UnresolvedOperand> patternOperands;
    SmallVector<Type> patternOperandTypes;
    if (utils::parsePattern(parser, patterns.back()) || parser.parseArrow() ||
        parser.parseKeyword("targets") ||
        utils::parseTargetAliasing<QubitType>(parser, *region, patternOperands,
                                              &patternOperandTypes)) {
      return failure();
    }
    regions.emplace_back(std::move(region));
    operands.emplace_back(std::move(patternOperands));
    operandTypes.emplace_back(std::move(patternOperandTypes));
  } while (llvm::succeeded(parser.parseOptionalKeyword("pattern")));

  patternsAttr = ArrayAttr::get(parser.getContext(), patterns);

  return success();
}

/**
 * @brief Print a pattern with associated targets.
 *
 * @details
 * The ifLet op uses a variadic number of patterns matched with aliased target
 * regions
 *
 * ```mlir
 * qc.ifLet(%q0 : !qc.quantum<int32>) []
 * pattern (21) targets(%a0 = %q1) {
 *   qc.x %a0 : !qc.qubit
 * }
 * pattern (23) targets(%a0 = %q1, %a1 = %q2) {
 *    qc.x %a0 : !qc.qubit
 *   qc.h %a1 : !qc.qubit
 * } : !qc.qubit, !qc.qubit
 * ```
 */
static void printPatternTargetAliasing(OpAsmPrinter& printer,
                                       RegionRange regions, ArrayAttr patterns,
                                       OperandRangeRange targetsIn,
                                       TypeRangeRange& targetTypes) {
  for (auto [region, targets, pattern, types] :
       llvm::zip(regions, targetsIn, patterns, targetTypes)) {
    printer.printNewline();
    printer << "pattern";
    utils::printPattern(printer, pattern);
    printer << " -> targets";
    utils::printTargetAliasing(printer, *region, targets, types);
  }
}

/**
 * @brief Get the value corresponding to @p qubit from the block arguments @p
 * qubits if @p qubit is a block argument, otherwise return @p qubit itself.
 */
inline Value getValueFromBlockArgument(Value qubit, ValueRange qubits) {
  if (auto blockArg = dyn_cast<BlockArgument>(qubit)) {
    assert(blockArg.getArgNumber() < qubits.size() &&
           "block argument index must be within qubits range");
    return qubits[blockArg.getArgNumber()];
  }
  return qubit;
}

/**
 * @brief Returns the number of operations implementing @p UnitaryInterface in
 * @p block.
 */
template <typename UnitaryInterface>
[[nodiscard]] size_t getNumBodyUnitaries(Block& block) {
  return static_cast<size_t>(llvm::count_if(
      block, [](Operation& op) { return isa<UnitaryInterface>(op); }));
}

/**
 * @brief Returns the @p i-th operation implementing @p UnitaryInterface in
 * @p block, reporting a fatal error if @p i is out of bounds.
 */
template <typename UnitaryInterface>
[[nodiscard]] UnitaryInterface getBodyUnitary(Block& block, size_t i) {
  auto unitaries = llvm::make_filter_range(
      block, [](Operation& op) { return isa<UnitaryInterface>(op); });
  auto it = std::next(unitaries.begin(), static_cast<std::ptrdiff_t>(i));
  if (it == unitaries.end()) {
    llvm::reportFatalUsageError("Unitary index out of bounds");
  }
  return cast<UnitaryInterface>(*it);
}

/**
 * @brief Returns the single operation implementing @p UnitaryInterface in
 * @p block, or a null interface if @p block does not contain exactly one.
 */
template <typename UnitaryInterface>
[[nodiscard]] UnitaryInterface getSoleBodyUnitary(Block& block) {
  auto unitaries = llvm::make_filter_range(
      block, [](Operation& op) { return isa<UnitaryInterface>(op); });
  auto it = unitaries.begin();
  if (it == unitaries.end()) {
    return {};
  }
  auto unitary = cast<UnitaryInterface>(*it);
  if (++it != unitaries.end()) {
    return {};
  }
  return unitary;
}

/**
 * @brief Inlines a modifier body and replaces the modifier with its results.
 *
 * @details Inlines the operations of @p body in front of @p op, substituting
 * the block arguments of @p body with @p blockArgReplacements, and replaces
 * @p op with the values yielded by the body's terminator.
 */
inline void inlineModifierBody(Operation* op, Block& body,
                               ValueRange blockArgReplacements,
                               RewriterBase& rewriter) {
  auto* terminator = body.getTerminator();
  const SmallVector<Value> results(terminator->getOperands());
  rewriter.inlineBlockBefore(&body, op, blockArgReplacements);
  rewriter.eraseOp(terminator);
  rewriter.replaceOp(op, results);
}

} // namespace mlir::utils
