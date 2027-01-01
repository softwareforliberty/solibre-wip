// Numbers with a set count of decimal places (basic-widgets, Numbers): the
// one rounding rule of the toolkit's progress percentage and number field.
// Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DECIMALS_H_
#define SOLIBRE_TOOLKIT_CORE_DECIMALS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A number as a whole count of 10^-`places`.
struct Decimal {
  std::int64_t count = 0;
  int places = 0;

  /// Whether both are the same count at the same places.
  bool operator==(const Decimal &other) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The largest count either side of 0: 10^9, the largest a number field takes,
/// at 6 places, the most it shows. Below 2^53, so every count is an exact
/// double.
inline constexpr std::int64_t kLargestCount = 1'000'000'000'000'000;

/// `value`, which is finite, at `places`, 0 to 6, rounded by its shortest
/// decimal digits to the nearest, halves away from zero. Beyond
/// `kLargestCount` it is one more than that, so that a number past the
/// farthest limit a number field takes is not taken for it.
[[nodiscard]] Decimal RoundTo(double value, int places);

/// The number `text` reads as, rounded to `places` as `RoundTo` rounds: an
/// optional `+` or `-`, then ASCII digits with at most one `.` among or
/// beside them and at least one digit, spaces around the whole ignored; none
/// for any other text.
[[nodiscard]] std::optional<Decimal> ParseDecimal(std::string_view text,
                                                  int places);

/// The number with exactly its places, `.` before them, `-` when below 0 and
/// no grouping.
[[nodiscard]] std::string TextOf(const Decimal &number);

/// The double nearest the number.
[[nodiscard]] double ValueOf(const Decimal &number);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DECIMALS_H_
