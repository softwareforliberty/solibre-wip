#include "number_syntax.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string_view>

namespace solibre::spreadsheet {

namespace {

constexpr std::size_t kMaxNumberBytes = 1024;

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

bool IsSign(char c) { return c == '-' || c == '+'; }

// Past an optional sign, the mantissa: digits with at most one dot, at least
// one digit. Moves `i` past it and says whether it was one.
bool ScanMantissa(std::string_view text, std::size_t &i) {
  int digits = 0;
  bool dot = false;
  for (; i < text.size(); ++i) {
    if (IsDigit(text[i])) {
      ++digits;
    } else if (text[i] == '.' && !dot) {
      dot = true;
    } else {
      break;
    }
  }
  return digits != 0;
}

// An exponent from `e` or `E`, an optional sign and at least one digit, to
// the end.
bool ScanExponent(std::string_view text, std::size_t i) {
  if (i >= text.size() || (text[i] != 'e' && text[i] != 'E')) {
    return false;
  }
  ++i;
  if (i < text.size() && IsSign(text[i])) {
    ++i;
  }
  const std::size_t first_digit = i;
  while (i < text.size() && IsDigit(text[i])) {
    ++i;
  }
  return i == text.size() && i > first_digit;
}

}  // namespace

bool IsNumberSyntax(std::string_view text) {
  std::size_t i = 0;
  if (i < text.size() && IsSign(text[i])) {
    ++i;
  }
  if (!ScanMantissa(text, i)) {
    return false;
  }
  return i == text.size() || ScanExponent(text, i);
}

std::optional<double> ParseNumber(std::string_view text) {
  if (text.size() > kMaxNumberBytes || !IsNumberSyntax(text)) {
    return std::nullopt;
  }
  std::array<char, kMaxNumberBytes + 1> buffer{};
  std::ranges::copy(text, buffer.begin());  // the last byte stays 0
  // The program never calls setlocale, so this reads `.` as the point.
  const double value = std::strtod(buffer.data(), nullptr);
  if (!std::isfinite(value)) {
    return std::nullopt;
  }
  return value;
}

std::string_view NumberDigits(double value, DigitBuffer &buffer) {
  if (value == 0) {
    return "0";
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  char *const end = buffer.data() + buffer.size();
  const auto result = std::to_chars(buffer.data(), end, value);
  return {buffer.data(),
          static_cast<std::size_t>(std::distance(buffer.data(), result.ptr))};
}

}  // namespace solibre::spreadsheet
