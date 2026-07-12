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

#include "Control.hpp"
#include "Operation.hpp"
#include "ir/Definitions.hpp"
#include "ir/Permutation.hpp"
#include "ir/operations/Control.hpp"
#include "ir/operations/Operation.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <ranges>
#include <set>
#include <vector>

namespace qc {

template <typename C>
concept Container = requires(C c, const C cc) {
  // Iterator requirements
  { c.begin() } -> std::input_or_output_iterator;
  { c.end() } -> std::input_or_output_iterator;
  { cc.begin() } -> std::input_or_output_iterator;
  { cc.end() } -> std::input_or_output_iterator;

  // Reverse iterator requirements
  { c.rbegin() } -> std::input_or_output_iterator;
  { cc.rbegin() } -> std::input_or_output_iterator;

  // Capacity requirements
  { c.empty() } -> std::convertible_to<bool>;
  { c.size() } -> std::convertible_to<std::size_t>;
};

template <template <typename...> typename C>
  requires Container<C<std::unique_ptr<Operation>>>
class OperationContainer : public Operation {
public:
  using iterator = std::ranges::iterator_t<C<std::unique_ptr<Operation>>>;
  using const_iterator =
      std::ranges::iterator_t<C<std::unique_ptr<const Operation>>>;

protected:
  C<std::unique_ptr<Operation>> ops;
  bool customGate;

public:
  explicit OperationContainer(bool isCustom = false) : customGate(isCustom) {};

  explicit OperationContainer(C<std::unique_ptr<Operation>> ops,
                              bool isCustom = false)
      : customGate(isCustom), ops(std::move(ops)) {}

  OperationContainer(const OperationContainer& co) : customGate(co.customGate) {
    ops.reserve(co.ops.size());
    std::ranges::transform(
        co.ops, std::back_inserter(ops),
        [](const std::unique_ptr<Operation>& el) { return el->clone(); });
  }

  [[nodiscard]] bool isCustomGate() const noexcept { return customGate; };

  [[nodiscard]] size_t getNqubits() const override {
    return getUsedQubits().size();
  }

  [[nodiscard]] bool isNonUnitaryOperation() const override {
    return std::ranges::any_of(
        ops, [](const auto& op) { return op->isNonUnitaryOperation(); });
  }

  [[nodiscard]] bool isClifford() const override {
    return std::ranges::all_of(ops,
                               [](const auto& op) { return op->isClifford(); });
  }

  [[nodiscard]] bool isGlobal(const size_t nQubits) const noexcept override {
    const auto& params = ops.front()->getParameter();
    const auto& t = ops.front()->getType();
    return getUsedQubits().size() == nQubits &&
           std::ranges::all_of(ops.cbegin() + 1, ops.cend(),
                               [&](const auto& operation) {
                                 return operation->isStandardOperation() &&
                                        operation->getNcontrols() == 0 &&
                                        operation->getType() == t &&
                                        operation->getParameter() == params;
                               });
  }

  [[nodiscard]] bool isSymbolicOperation() const override {
    return std::ranges::any_of(
        ops, [](const auto& op) { return op->isSymbolicOperation(); });
  }

  void addControl(Control c) override {
    controls.insert(c);
    // we can just add the controls to each operation, as the operations will
    // check if they already act on the control qubits.
    for (const auto& op : ops) {
      op->addControl(c);
    }
  }

  void clearControls() override {
    // we remove just our controls from nested operations
    removeControls(controls);
  }

  void removeControl(Control c) override {
    // first we iterate over our controls and
    // check if we are actually allowed to remove them
    if (controls.erase(c) == 0) {
      throw std::runtime_error(
          "Cannot remove control from compound operation as it "
          "is not a control.");
    }

    for (const auto& op : ops) {
      op->removeControl(c);
    }
  }

  Controls::iterator removeControl(Controls::iterator it) override {
    for (const auto& op : ops) {
      op->removeControl(*it);
    }

    return controls.erase(it);
  }

  [[nodiscard]] bool actsOn(Qubit i) const override {
    return std::ranges::any_of(ops,
                               [&i](const auto& op) { return op->actsOn(i); });
  }

  void addDepthContribution(std::vector<std::size_t>& depths) const override {
    for (const auto& op : ops) {
      op->addDepthContribution(depths);
    }
  }

  [[nodiscard]] auto getUsedQubitsPermuted(const Permutation& perm) const
      -> std::set<Qubit> override {
    std::set<Qubit> usedQubits{};
    for (const auto& op : ops) {
      usedQubits.merge(op->getUsedQubitsPermuted(perm));
    }
    return usedQubits;
  }

  [[nodiscard]] auto commutesAtQubit(const Operation& other,
                                     const Qubit& qubit) const
      -> bool override {
    return std::ranges::all_of(ops, [&other, &qubit](const auto& op) {
      return op->commutesAtQubit(other, qubit);
    });
  }

  void invert() override {
    for (const auto& op : ops) {
      op->invert();
    }
  }

  void apply(const Permutation& permutation) override {
    Operation::apply(permutation);
    for (const auto& op : ops) {
      op->apply(permutation);
    }
  }

  // Iterators (pass-through)
  auto begin() noexcept { return ops.begin(); }
  [[nodiscard]] auto begin() const noexcept { return ops.begin(); }
  [[nodiscard]] auto cbegin() const noexcept { return ops.cbegin(); }
  auto end() noexcept { return ops.end(); }
  [[nodiscard]] auto end() const noexcept { return ops.end(); }
  [[nodiscard]] auto cend() const noexcept { return ops.cend(); }
  auto rbegin() noexcept { return ops.rbegin(); }
  [[nodiscard]] auto rbegin() const noexcept { return ops.rbegin(); }
  [[nodiscard]] auto crbegin() const noexcept { return ops.crbegin(); }
  auto rend() noexcept { return ops.rend(); }
  [[nodiscard]] auto rend() const noexcept { return ops.rend(); }
  [[nodiscard]] auto crend() const noexcept { return ops.crend(); }

  // Capacity (pass-through)
  [[nodiscard]] bool empty() const noexcept { return ops.empty(); }
  [[nodiscard]] std::size_t size() const noexcept { return ops.size(); }

  void dumpOpenQASM(std::ostream& /*of*/,
                    const QubitIndexToRegisterMap& /*qubitMap*/,
                    const BitIndexToRegisterMap& /*bitMap*/, size_t /*indent*/,
                    bool /*openQASM3*/) const override {
    throw std::invalid_argument("Not Implemented!");
  }
};
} // namespace qc

template <template <typename...> typename C>
struct std::hash<qc::OperationContainer<C>> {
  std::size_t operator()(const qc::OperationContainer<C>& co) const noexcept {
    std::size_t seed = 0U;
    for (const auto& op : co) {
      qc::hashCombine(seed, std::hash<qc::Operation>{}(*op));
    }
    return seed;
  }
}; // namespace std
