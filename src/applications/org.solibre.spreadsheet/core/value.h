// What a cell's input means (spreadsheet R2, R5): empty, a number, a text or
// an error. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_VALUE_H_
#define SOLIBRE_SPREADSHEET_CORE_VALUE_H_

#include <cstdint>
#include <string_view>

// Plain data: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace solibre::spreadsheet {

enum class ErrorCode : std::uint8_t {
  kRef,
  kDivZero,
  kName,
  kValue,
  kCycle,
  kParse,  // `#ERROR!`
};

/// The error's text: `#REF!`, `#DIV/0!`, `#NAME?`, `#VALUE!`, `#CYCLE!`,
/// `#ERROR!`.
[[nodiscard]] constexpr std::string_view ErrorText(ErrorCode code) {
  switch (code) {
    case ErrorCode::kRef:
      return "#REF!";
    case ErrorCode::kDivZero:
      return "#DIV/0!";
    case ErrorCode::kName:
      return "#NAME?";
    case ErrorCode::kValue:
      return "#VALUE!";
    case ErrorCode::kCycle:
      return "#CYCLE!";
    case ErrorCode::kParse:
      return "#ERROR!";
  }
  return "#ERROR!";
}

enum class ValueKind : std::uint8_t { kEmpty, kNumber, kText, kError };

/// A value during evaluation: text is a view into a formula's literals, a
/// cell's input or a staged value, alive for the evaluation. No allocation.
struct Value {
  ValueKind kind = ValueKind::kEmpty;
  ErrorCode error = ErrorCode::kValue;
  double number = 0;
  std::string_view text;

  static Value Empty() { return {}; }
  static Value Number(double n) {
    return {.kind = ValueKind::kNumber,
            .error = ErrorCode::kValue,
            .number = n,
            .text = {}};
  }
  static Value Text(std::string_view t) {
    return {.kind = ValueKind::kText,
            .error = ErrorCode::kValue,
            .number = 0,
            .text = t};
  }
  static Value Error(ErrorCode e) {
    return {.kind = ValueKind::kError, .error = e, .number = 0, .text = {}};
  }
  [[nodiscard]] bool IsError() const { return kind == ValueKind::kError; }
};

/// What an input is (R2).
enum class InputKind : std::uint8_t { kEmpty, kFormula, kNumber, kText };

/// Classifies an input: empty; starting with `=`, a formula; in Number syntax
/// with a finite double, a number; any other a text. Never trims or changes
/// the input.
[[nodiscard]] InputKind Classify(std::string_view input);

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes)

#endif  // SOLIBRE_SPREADSHEET_CORE_VALUE_H_
