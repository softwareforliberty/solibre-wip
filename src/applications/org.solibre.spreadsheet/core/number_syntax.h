// Number syntax (spreadsheet Definitions) read and written locale-free
// (ADR 0018, research/libcxx-charconv-double.md). Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_NUMBER_SYNTAX_H_
#define SOLIBRE_SPREADSHEET_CORE_NUMBER_SYNTAX_H_

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace solibre::spreadsheet {

/// Whether `text` is in Number syntax: an optional sign, digits with at most
/// one `.` (at least one digit), optionally an exponent; nothing else.
[[nodiscard]] bool IsNumberSyntax(std::string_view text);

/// The nearest double of `text`, when it is in Number syntax and finite. The
/// checked bytes are copied to a bounded buffer for `strtod`, so a text over
/// 1,024 bytes, longer than any input, is none.
[[nodiscard]] std::optional<double> ParseNumber(std::string_view text);

/// Room for the longest digits of a double, `-2.2250738585072014e-308`.
inline constexpr std::size_t kMostDigitBytes = 32;
using DigitBuffer = std::array<char, kMostDigitBytes>;

/// The shortest digits that read back as `value`, `-0` as `0`, written into
/// `buffer`, which holds the longest of them.
[[nodiscard]] std::string_view NumberDigits(double value, DigitBuffer &buffer);

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_CORE_NUMBER_SYNTAX_H_
