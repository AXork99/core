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

#include "ir/Definitions.hpp"
#include "ir/Permutation.hpp"
#include "ir/Register.hpp"
#include "ir/operations/CompoundOperation.hpp"
#include "ir/operations/Operation.hpp"
#include "ir/operations/OperationContainer.hpp"
#include "ir/operations/Pattern.hpp"
#include "ir/operations/SymbolicOperation.hpp"

#include <netdb.h>

#include <array>
#include <concepts>
#include <cstddef>
#include <list>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace qc {

using space::HilbertSpace;

template <typename T> using Wrapper = std::array<T, 1>;

class MatchOperation final : public OperationContainer<std::list> {
  struct Branch : public OperationContainer<Wrapper> {
    std::unique_ptr<Pattern> pat;

    Branch(std::unique_ptr<Pattern> pat, std::unique_ptr<Operation> op)
        : pat(std::move(pat)), OperationContainer({std::move(op)}) {}

    Branch(const Branch& co)
        : pat(co.pat->clone()), OperationContainer({co.ops.at(0)->clone()}) {}

    Branch& operator=(const Branch& co) {
      ops[0] = co.ops[0]->clone();
      pat = co.pat->clone();
      return *this;
    }

    [[nodiscard]] std::unique_ptr<Operation> clone() const override {
      return std::make_unique<Branch>(*this);
    }
  };
  // std::vector<const QuantumVariable*> vars;
  // std::unique_ptr<Operation>
  //     isometry; // Should be extended to true isometry later

public:
  MatchOperation() = default;
  MatchOperation(const MatchOperation& co) = default;

  MatchOperation& branch(std::unique_ptr<Pattern> pat,
                         std::unique_ptr<Operation> op) {
    this->ops.push_back(std::make_unique<MatchOperation::Branch>(
        std::move(pat), std::move(op)));
  }

  template <typename H, space::SpaceRange<H> P>
  MatchOperation& branch(P forEach,
                         std::unique_ptr<SymbolicOperation> template_op) {
    for (const auto& in : forEach) {
      // TODO
    }
  }

  MatchOperation& operator=(const MatchOperation& co);

  [[nodiscard]] std::unique_ptr<Operation> clone() const override {
    return std::make_unique<MatchOperation>(*this);
  }

  // FOR LATER MAYBE:

  // [[nodiscard]] bool equals(const Operation& op, const Permutation& perm1,
  //                           const Permutation& perm2) const override;

  // std::ostream& print(std::ostream& os, const Permutation& permutation,
  //                     std::size_t prefixWidth,
  //                     std::size_t nqubits) const override;

  /// Checks whether operation commutes with other operation on a given qubit.
  // [[nodiscard]] auto commutesAtQubit(const Operation& /*other*/,
  //                                    const Qubit& /*qubit*/) const
  //     -> bool override;

  // [[nodiscard]] auto isInverseOf(const Operation& /*other*/) const
  //     -> bool override;

  // void invert() override;
};
} // namespace qc

// template <> struct std::hash<qc::MatchOperation> {
//   std::size_t operator()(qc::MatchOperation const& op) const noexcept {}
// };
