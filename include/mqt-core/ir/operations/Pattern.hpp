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
#include "ir/Register.hpp"
#include "ir/operations/IfElseOperation.hpp"

#include <netdb.h>

#include <bitset>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <memory>
#include <ranges>
#include <string>
#include <typeinfo>
#include <utility>

namespace qc {

namespace space {

template <typename H> struct traits;

template <typename H>
concept CompleteSpace = requires(H v) {
  { space::traits<H>::SIZE_BITS } -> std::convertible_to<std::size_t>;

  { space::traits<H>::ZERO } -> std::convertible_to<H>;

  {
    space::traits<H>::bitMap(v)
  } -> std::convertible_to<std::bitset<space::traits<H>::SIZE_BITS>>;

  { space::traits<H>::repr() } -> std::convertible_to<std::string>;

  // { space::traits<H>::cardinality() } -> std::convertible_to<std::size_t>;

  requires std::same_as<
      std::ranges::range_value_t<decltype(space::traits<H>::range())>, H>;
};

template <typename H>
concept SubSpace = requires(typename space::traits<H>::value_type v) {
  { space::traits<H>::SIZE_BITS } -> std::convertible_to<std::size_t>;

  {
    space::traits<H>::bitMap(v)
  } -> std::convertible_to<std::bitset<space::traits<H>::SIZE_BITS>>;

  { space::traits<H>::repr() } -> std::convertible_to<std::string>;

  requires std::same_as<
      std::ranges::range_value_t<decltype(space::traits<H>::range())>,
      typename space::traits<H>::value_type>;

  { space::traits<H>::contains(v) } -> std::convertible_to<bool>;
};

template <typename H>
concept HilbertSpace = CompleteSpace<H> || SubSpace<H>;

template <HilbertSpace H> struct space_value;

template <CompleteSpace H> struct space_value<H> {
  using type = H;
};

template <SubSpace H> struct space_value<H> {
  using type = typename space::traits<H>::value_type;
};

template <HilbertSpace H> using space_value_t = typename space_value<H>::type;

template <typename H, space_value_t<H> val>
concept Contains = space::traits<H>::contains(val) || CompleteSpace<H>;

template <typename R, typename H>
concept SpaceRange =
    std::same_as<std::ranges::range_value_t<R>, space_value_t<H>>;

// Integral traits
template <std::integral H> struct space::traits<H> {
  static constexpr std::size_t SIZE_BITS = sizeof(H) * CHAR_BIT;
  static constexpr H ZERO = 0;

  static constexpr std::bitset<SIZE_BITS> bitMap(const H& v) {
    return static_cast<std::uint64_t>(v);
  }

  static constexpr std::size_t cardinality() {
    using L = std::numeric_limits<H>;
    return std::size_t{L::max()} - std::size_t{L::min()} + 1;
  }

  static constexpr auto range() {
    return std::views::iota(std::numeric_limits<H>::min(),
                            std::numeric_limits<H>::max());
  }

  static constexpr std::string repr() {
    return std::format("<{}>", typeid(H).name());
  }
};

template <HilbertSpace H, ComparisonKind cmp, H... vals>
struct Partition : space::traits<Partition<H, cmp, vals...>> {};

template <HilbertSpace H, H... vals>
  requires(Contains<H, vals> && ...)
struct space::traits<Partition<H, ComparisonKind::Eq, vals...>>
    : public space::traits<H> {

  using value_type = H;

  static constexpr std::array<H, sizeof...(vals)> VALUES{vals...};

  static constexpr auto range() { return std::span{VALUES}; }

  static constexpr bool contains(const H& v) { return ((v == vals) || ...); }

  static constexpr std::string repr() {
    return space::traits<H>::repr() +
           std::format(" {{{}}}", (std::format("{}", vals) + ...));
  }
};

template <HilbertSpace H, ComparisonKind cmp, H val>
  requires(cmp != ComparisonKind::Eq &&
           requires(space_value_t<H> h) {
             { h <= val };
             { h >= val };
             { h > val };
             { h < val };
             { h != val };
           })
struct space::traits<Partition<H, cmp, val>> : public space::traits<H> {
  using value_type = H;

  static constexpr bool contains(const H& v) {
    if constexpr (SubSpace<H> && !space::traits<H>::contains(v)) {
      return false;
    }
    if constexpr (cmp == Neq) {
      return v != val;
    } else if constexpr (cmp == Geq) {
      return v >= val;
    } else if constexpr (cmp == Gt) {
      return v > val;
    } else if constexpr (cmp == Leq) {
      return v <= val;
    } else if constexpr (cmp == Lt) {
      return v < val;
    }
    unreachable();
  }
  static constexpr auto range() {
    constexpr auto r = space::traits<H>::range();
    if constexpr (cmp == Gt) {
      return r | std::views::filter([](const H& x) { return x > val; });
    } else if constexpr (cmp == Geq) {
      return r | std::views::filter([](const H& x) { return x >= val; });
    } else if constexpr (cmp == Lt) {
      return r | std::views::filter([](const H& x) { return x < val; });
    } else if constexpr (cmp == Leq) {
      return r | std::views::filter([](const H& x) { return x <= val; });
    } else if constexpr (cmp == Neq) {
      return r | std::views::filter([](const H& x) { return x != val; });
    }
    unreachable();
  }
  static constexpr std::string repr(const H& v) {
    if constexpr (cmp == Neq) {
      return space::traits<H>::repr() + " != " + std::format("{}", v);
    } else if constexpr (cmp == Geq) {
      return space::traits<H>::repr() + " >= " + std::format("{}", v);
    } else if constexpr (cmp == Gt) {
      return space::traits<H>::repr() + " > " + std::format("{}", v);
    } else if constexpr (cmp == Leq) {
      return space::traits<H>::repr() + " <= " + std::format("{}", v);
    } else if constexpr (cmp == Lt) {
      return space::traits<H>::repr() + " < " + std::format("{}", v);
    }
    unreachable();
  }
};

} // namespace space

struct QuantumVariable {
  std::string name;
  const QuantumRegister* reg = nullptr;
  virtual ~QuantumVariable() = default;
  explicit QuantumVariable(std::string name) : name(std::move(name)) {}

  [[nodiscard]] virtual constexpr std::size_t size() const noexcept = 0;
};

template <space::CompleteSpace H> struct Quantum;

struct Pattern {
  const QuantumVariable* var;
  virtual ~Pattern() = default;
  explicit Pattern(const QuantumVariable* var = nullptr) : var(var) {}

  [[nodiscard]] virtual constexpr std::string repr() const noexcept = 0;
  [[nodiscard]] virtual std::unique_ptr<Pattern> clone() const = 0;
};

template <space::CompleteSpace H> struct SimplePattern : public Pattern {
  H val;

  SimplePattern(const QuantumVariable* var, space::space_value_t<H> value)
      : Pattern{var}, val(value) {}

  SimplePattern(const SimplePattern<H>& pat) : Pattern(pat.var), val(pat.val) {}

  [[nodiscard]] std::string constexpr repr() const noexcept override {
    auto m = space::traits<H>::bitMap(val);
    return "TO MLIR"; // TODO
  }

  [[nodiscard]] std::unique_ptr<Pattern> clone() const override {
    return std::make_unique<SimplePattern>(*this);
  }
};

template <space::HilbertSpace H> struct CmpPattern : public Pattern {
  ComparisonKind cmp;
  space::space_value_t<H> to;

  CmpPattern(const QuantumVariable* var, ComparisonKind cmp,
             space::space_value_t<H> value)
      : Pattern{var}, cmp(cmp), to(value) {}

  CmpPattern(const CmpPattern<H>& pat)
      : Pattern(pat.var), to(pat.to), cmp(pat.cmp) {}

  [[nodiscard]] std::string constexpr repr() const noexcept override {
    auto m = space::traits<H>::bitMap(to);
    return "TO MLIR"; // TODO
  };

  [[nodiscard]] std::unique_ptr<Pattern> clone() const override {
    return std::make_unique<CmpPattern>(*this);
  }
};

template <space::CompleteSpace H> struct Quantum : QuantumVariable {
  H initialValue;
  [[nodiscard]] std::size_t constexpr size() const noexcept override {
    return space::traits<H>::SIZE_BITS;
  }

  // NOLINTNEXTLINE(google-explicit-constructor)
  Quantum(H initial = space::traits<H>::ZERO, const std::string& regName = "")
      : QuantumVariable(regName.empty() ? generateName() : regName),
        initialValue(initial) {}

  auto operator==(H val) -> decltype(auto) { return SimplePattern(this, val); }

  auto operator<=(H val) -> decltype(auto) {
    static_assert(
        requires(H a, H b) {
          { a <= b } -> std::convertible_to<bool>;
        }, "Type doesn't support operator");
    return CmpPattern(this, Leq, val);
  }

  auto operator>(H val) -> decltype(auto) {
    static_assert(
        requires(H a, H b) {
          { a > b } -> std::convertible_to<bool>;
        }, "Type doesn't support operator");
    return CmpPattern<H>(this, Gt, val);
  }

  auto operator<(H val) -> decltype(auto) {
    static_assert(
        requires(H a, H b) {
          { a >= b } -> std::convertible_to<bool>;
        }, "Type doesn't support operator");
    return CmpPattern<H>(this, Geq, val);
  }

  auto operator!=(H val) -> decltype(auto) {
    static_assert(
        requires(H a, H b) {
          { a != b } -> std::convertible_to<bool>;
        }, "Type doesn't support operator");
    return CmpPattern<H>(this, Neq, val);
  }

private:
  static std::string generateName() {
    static std::size_t counter = 0;
    return space::traits<H>::repr() + std::to_string(counter++);
  }
};
} // namespace qc

// template <typename Ret, typename F, typename... Args>
// static constexpr std::optional<Ret> toOptional(F&& f, Args&&... args) {
//   if constexpr (std::is_convertible_v<std::invoke_result_t<F, Args...>, Ret>)
//   {
//     return std::invoke(std::forward<F>(f), std::forward<Args>(args)...);
//   }
//   return std::nullopt;
// }

// namespace details {
// template <typename P, typename S>
// concept iterable_partition_def =
//     std::ranges::range<P> &&
//     std::same_as<std::ranges::range_value_t<P>,
//                  typename space::traits<S>::value_type>;
// } // namespace details

// // Base concept for partition definitions, used to generate bitmasks
// // Must be either a range over Hilbert Space or
// // define it via space::traits
// template <typename P, typename S>
// concept iterable_partition =
//     details::iterable_partition_def<P, S> || requires(P& p) {
//       { space::traits<S>::iterator(p) } ->
//       details::iterable_partition_def<S>;
//     };

// Specialization that introduces an explicit complement
// Leads to two patterns forming
// Will be checked at runtime to ensure no overlap
// Effectively models if-else
// template <typename P, typename S>
// concept dual_partition = iterable_partition<P, S> && requires(P p) {
//   { space::traits<S>::complement(p) } -> iterable_partition<S>;
// };
