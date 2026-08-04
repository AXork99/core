// Copyright (c) 2023 - 2026 Chair for Design Automation, TUM
// Copyright (c) 2025 - 2026 Munich Quantum Software Company GmbH
// All rights reserved.
//
// SPDX-License-Identifier: MIT
//
// Licensed under the MIT License

#ifndef QC_ATTRIBUTES
#define QC_ATTRIBUTES

include "mlir/IR/EnumAttr.td"
include "mlir/IR/AttrTypeBase.td"
include "mlir/IR/BuiltinAttributes.td"

include "mlir/Dialect/QC/IR/QCDialect.td"

class QCAttr<string name, string attrmMnemonic, list<Trait> traits = []>
    : AttrDef<QCDialect, name, traits> {
  let mnemonic = attrmMnemonic;
  let attrName = name;
}

//===----------------------------------------------------------------------===//
// Gate kinds
//===----------------------------------------------------------------------===//

def QCGateKind
    : I32EnumAttr<"QCGateKind", "single qubit gate kind",
                  [I32EnumAttrCase<"X", 0>, I32EnumAttrCase<"Y", 1>,
                   I32EnumAttrCase<"Z", 2>, I32EnumAttrCase<"H", 3>,

                   I32EnumAttrCase<"RX", 4>, I32EnumAttrCase<"RY", 5>,
                   I32EnumAttrCase<"RZ", 6>]> {
  let genSpecializedAttr = 1;
}

//===----------------------------------------------------------------------===//
// Gate attribute
//===----------------------------------------------------------------------===//

def GateAttr : QCAttr<"GateAttr", "gate"> {

  let parameters = (ins QCGateKind:$kind, OptionalAttr<ArrayAttr>:$parameters);

  let assemblyFormat = "`<` $kind (`,` $parameters^)? `>`";
}

//===----------------------------------------------------------------------===//
// Gate mask attributes
//===----------------------------------------------------------------------===//

def GateMaskAttr : QCAttr<"GateMaskAttr", "mask"> {

  let parameters = (ins AnyInteger:$mask, GateAttr:$gate);

  let assemblyFormat = "`<` $mask `,` $gate `>`";
}

def BroadcastGateAttr : QCAttr<"BroadcastGateAttr", "broadcast"> {
  let parameters = (ins GateAttr:$gate);
  let assemblyFormat = "`<` $gate `>`";
}

#endif
