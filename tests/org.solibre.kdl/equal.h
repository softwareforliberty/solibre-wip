// R58's equality of two documents, for the tests and the round-trip fuzzer:
// nodes match in order, with the same type annotations, names, arguments,
// properties in order, children and children blocks. Strings are equal,
// numbers have the same value and integer-ness, `#nan` equals `#nan` and
// `-0.0` does not equal `0.0`. Positions are ignored.
#ifndef SOLIBRE_KDL_TESTS_EQUAL_H_
#define SOLIBRE_KDL_TESTS_EQUAL_H_

#include <kdl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace solibre::kdl::testing {

// Integers up to this size are exact in a double.
inline constexpr double kExactIntegerLimit = 9007199254740992.0;

/// The digits of an integer as written, less the `_` that may sit between.
inline std::string Digits(std::string_view text) {
  std::string digits;
  std::ranges::copy_if(text, std::back_inserter(digits),
                       [](char c) { return c != '_'; });
  return digits;
}

inline bool EqualNumbers(const Number &a, const Number &b) {
  if (a.is_integer != b.is_integer) {
    return false;
  }
  if (std::isnan(a.value) || std::isnan(b.value)) {
    return std::isnan(a.value) && std::isnan(b.value);
  }
  if (a.value != b.value || std::signbit(a.value) != std::signbit(b.value)) {
    return false;
  }
  // A double stands for an integer exactly only up to 2^53; past it, the
  // digits say which integer it was.
  const bool exact = std::fabs(a.value) < kExactIntegerLimit;
  return !a.is_integer || exact || Digits(a.text) == Digits(b.text);
}

inline bool EqualValues(const Value &a, const Value &b) {
  if (a.type != b.type || a.data.index() != b.data.index()) {
    return false;
  }
  if (const auto *number = std::get_if<Number>(&a.data)) {
    return EqualNumbers(*number, std::get<Number>(b.data));
  }
  if (const auto *text = std::get_if<std::string>(&a.data)) {
    return *text == std::get<std::string>(b.data);
  }
  if (const auto *flag = std::get_if<bool>(&a.data)) {
    return *flag == std::get<bool>(b.data);
  }
  return true;  // Both are #null.
}

// Comparing documents recurses once for each level of children blocks.
// NOLINTBEGIN(misc-no-recursion)
inline bool EqualNodes(const std::vector<Node> &a, const std::vector<Node> &b);

inline bool EqualNode(const Node &a, const Node &b) {
  if (a.type != b.type || a.name != b.name ||
      a.has_children != b.has_children ||
      a.arguments.size() != b.arguments.size() ||
      a.properties.size() != b.properties.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.arguments.size(); ++i) {
    if (!EqualValues(a.arguments[i], b.arguments[i])) {
      return false;
    }
  }
  for (std::size_t i = 0; i < a.properties.size(); ++i) {
    if (a.properties[i].first != b.properties[i].first ||
        !EqualValues(a.properties[i].second, b.properties[i].second)) {
      return false;
    }
  }
  return EqualNodes(a.children, b.children);
}

inline bool EqualNodes(const std::vector<Node> &a, const std::vector<Node> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (!EqualNode(a[i], b[i])) {
      return false;
    }
  }
  return true;
}
// NOLINTEND(misc-no-recursion)

/// Whether two documents are equal as R58 says.
inline bool Equal(const Document &a, const Document &b) {
  return EqualNodes(a.nodes, b.nodes);
}

}  // namespace solibre::kdl::testing

#endif  // SOLIBRE_KDL_TESTS_EQUAL_H_
