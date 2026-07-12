// Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
// Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
// All rights reserved.
//
// SPDX-License-Identifier: MIT
//
// Licensed under the MIT License

#ifndef MLIR_DIALECT_QC_IR_QCTYPES_TD
#define MLIR_DIALECT_QC_IR_QCTYPES_TD

include "mlir/Dialect/QC/IR/QCDialect.td"

include "mlir/IR/AttrTypeBase.td"
include "mlir/IR/BuiltinTypeInterfaces.td"

class QCType<string name, string typeMnemonic, list<Trait> traits = []>
    : TypeDef<QCDialect, name, traits> {
  let mnemonic = typeMnemonic;
}

def QubitType : QCType<"Qubit", "qubit", [MemRefElementTypeInterface]> {
  let summary = "QC qubit reference type";
  let description = [{
    The `!qc.qubit` type represents a reference to a quantum bit in the QC dialect.
    Operations using this type modify qubits in place using reference semantics, similar to how classical imperative languages handle mutable references.
  }];
}

// ===== MY CONTRIBUTION STARTS HERE ======

def QuantumType : QCType<"Quantum", "quantum", [MemRefElementTypeInterface]> {
  let summary = "A qubit, optionally interpreted as an encoded classical type";
  let description = [{
    `!qc.quantum<T>` denotes a *register* of qubits collectively interpreted
    as classical type `T` (e.g. `!qc.quantum<i32>` is a 32-qubit register).
    This form decomposes into many bare `!qc.QubitType` values during lowering.
  }];

  let parameters = (ins "Type":$elementType);
  let assemblyFormat = "`<` $elementType `>`";
  let genVerifyDecl = 1;

  let extraClassDeclaration = [{
    size_t getNumQubits() const;
  }];
}

def QuantumElement
    : AnyTypeOf<[QubitType, QuantumType], "single qubit or qubit register">;

#endif // MLIR_DIALECT_QC_IR_QCTYPES_TD
