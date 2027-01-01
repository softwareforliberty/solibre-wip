// Rounds, writes and reads numbers with a set count of decimal places.
#include "decimals.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::toolkit::detail {
namespace {

// Room for the shortest fixed digits of any double: the smallest has 324
// places after its point, the largest 309 before it.
constexpr std::size_t kFixedDigits = 400;
// The base of the digits, and the first digit that rounds a count up.
constexpr std::int64_t kBase = 10;
constexpr int kHalf = 5;

// Whether `text` holds nothing but ASCII digits.
bool AreDigits(std::string_view text) {
  return std::ranges::all_of(
      text, [](char each) { return each >= '0' && each <= '9'; });
}

// The digit at `index` of the digits after a point, 0 past their end.
int DigitAt(std::string_view digits, std::size_t index) {
  return index < digits.size() ? digits[index] - '0' : 0;
}

// What every count beyond the largest becomes.
constexpr std::int64_t kBeyond = kLargestCount + 1;

// `count` with one more digit at its end, at most `kBeyond`.
std::int64_t Shifted(std::int64_t count, int digit) {
  return std::min((count * kBase) + digit, kBeyond);
}

// The count at `places` of the digits `whole` before a point and `fraction`
// after it, rounded to the nearest.
std::int64_t CountOf(std::string_view whole, std::string_view fraction,
                     int places) {
  const auto kept = static_cast<std::size_t>(places);
  std::int64_t count = 0;
  for (const char digit : whole) {
    count = Shifted(count, digit - '0');
  }
  for (std::size_t i = 0; i < kept; ++i) {
    count = Shifted(count, DigitAt(fraction, i));
  }
  return DigitAt(fraction, kept) >= kHalf ? std::min(count + 1, kBeyond)
                                          : count;
}

}  // namespace

Decimal RoundTo(double value, int places) {
  std::array<char, kFixedDigits> buffer{};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  char *const end = buffer.data() + buffer.size();
  const auto written =
      std::to_chars(buffer.data(), end, value, std::chars_format::fixed);
  const std::string_view digits(
      buffer.data(),
      static_cast<std::size_t>(std::distance(buffer.data(), written.ptr)));
  // A finite number's fixed digits always read as a number.
  return ParseDecimal(digits, places).value_or(Decimal{.places = places});
}

std::optional<Decimal> ParseDecimal(std::string_view text, int places) {
  text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
  text = text.substr(0, text.find_last_not_of(' ') + 1);
  const bool negative = text.starts_with('-');
  if (negative || text.starts_with('+')) {
    text.remove_prefix(1);
  }
  const std::size_t point = text.find('.');
  const std::string_view fraction = point == std::string_view::npos
                                        ? std::string_view()
                                        : text.substr(point + 1);
  const std::string_view whole = text.substr(0, point);
  if (!AreDigits(whole) || !AreDigits(fraction) ||
      (whole.empty() && fraction.empty())) {
    return std::nullopt;
  }
  const std::int64_t count = CountOf(whole, fraction, places);
  return Decimal{.count = negative ? -count : count, .places = places};
}

std::string TextOf(const Decimal &number) {
  const auto places = static_cast<std::size_t>(number.places);
  std::string text = std::to_string(std::abs(number.count));
  if (text.size() <= places) {
    text.insert(0, places + 1 - text.size(), '0');
  }
  if (places > 0) {
    text.insert(text.size() - places, 1, '.');
  }
  return number.count < 0 ? "-" + text : text;
}

double ValueOf(const Decimal &number) {
  // Both are exact doubles, so the quotient is the double nearest the number.
  double scale = 1;
  for (int i = 0; i < number.places; ++i) {
    scale *= static_cast<double>(kBase);
  }
  return static_cast<double>(number.count) / scale;
}

}  // namespace solibre::toolkit::detail
