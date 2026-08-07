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

#include <llvm/ADT/TypeSwitch.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/Support/Casting.h>
#include <llvm/Support/LogicalResult.h>
#include <llvm/Support/raw_ostream.h>
#include <mlir/IR/BuiltinTypes.h>

#include <cstddef>

namespace mlir::qc {

LogicalResult QuantumType::verify(function_ref<InFlightDiagnostic()> emitError,
                                  Type elementType) {
  if (llvm::isa<QuantumType>(elementType)) {
    return emitError()
           << "Quantum type cannot wrap a quantum "
           << llvm::dyn_cast<QuantumType>(elementType).getElementType()
           << " type!";
  }
  if (llvm::isa<QubitType>(elementType)) {
    return emitError() << "Quantum type cannot wrap a qubit type!";
  }
  // This should be changed in the future
  if (!llvm::isa<IntegerType>(elementType)) {
    return emitError() << "UNIMPLEMENTED: Only currently supported quantum "
                          "type is int! (got "
                       << elementType << ")";
  }
  return success();
}

size_t QuantumType::getNumQubits() const {
  Type elem = getElementType();
  return TypeSwitch<Type, size_t>(getElementType())
      .Case<IntegerType>([](IntegerType t) { return t.getWidth(); })
      .Default([](Type) -> size_t {
        llvm_unreachable("unsupported !qc.quantum element type");
      });
}

} // namespace mlir::qc
