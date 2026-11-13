// A KDL v2 parser: the one public header of the KDL library. Pure; no
// system call and no exception.
#ifndef SOLIBRE_KDL_KDL_H_
#define SOLIBRE_KDL_KDL_H_

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace solibre::kdl {

/// A number as written, and its value.
struct Number {
  std::string text;
  double value = 0;
  bool is_integer = false;
};

/// The value `#null`.
struct Null {};

/// An argument or a property's value: a string, a number, a boolean or null,
/// with its type annotation when it has one.
struct Value {
  std::variant<std::string, Number, bool, Null> data;
  std::optional<std::string> type;
};

struct Node {
  std::optional<std::string> type;
  std::string name;
  std::vector<Value> arguments;
  /// In order of first appearance; a property written twice keeps its first
  /// place and its last value.
  std::vector<std::pair<std::string, Value>> properties;
  std::vector<Node> children;
  /// Whether the node had a children block, even an empty one.
  bool has_children = false;
  std::size_t line = 0;    // 1-based
  std::size_t column = 0;  // 1-based, in code points
};

struct Document {
  std::vector<Node> nodes;
};

/// Where and why a document can't be parsed.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with one helper to print it.
struct ParseError {
  std::size_t line = 0;    // 1-based
  std::size_t column = 0;  // 1-based, in code points
  std::string problem;

  /// `<line>:<column>: <problem>`.
  [[nodiscard]] std::string Message() const {
    return std::to_string(line) + ":" + std::to_string(column) + ": " + problem;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Parses a whole document of KDL 2.0.0, or says where and why it can't.
/// Nesting deeper than 64 is the problem `nested too deeply`.
std::expected<Document, ParseError> Parse(std::string_view text);

}  // namespace solibre::kdl

#endif  // SOLIBRE_KDL_KDL_H_
