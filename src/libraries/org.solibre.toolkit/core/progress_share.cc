// A progress bar's share of its track and its percentage's text.
#include "progress_share.h"

#include <algorithm>
#include <cstdint>
#include <string>

#include "decimals.h"

namespace solibre::toolkit::detail {
namespace {

// The places of a thousandth.
constexpr int kThousandthPlaces = 3;
// The places that 100 times a value moves its point by.
constexpr int kPercentPlaces = 2;

}  // namespace

// NaN compares false with both.
bool IsShare(double value) { return value >= 0 && value <= 1; }

int Thousandths(double value) {
  return static_cast<int>(RoundTo(value, kThousandthPlaces).count);
}

std::string PercentageText(double value, int places) {
  // A percentage's count at `places` is the value's at two places more.
  std::int64_t count = RoundTo(value, places + kPercentPlaces).count;
  const std::int64_t whole = RoundTo(1, places + kPercentPlaces).count;
  if (value < 1) {
    count = std::min(count, whole - 1);
  }
  return TextOf({.count = count, .places = places}) + "%";
}

std::string WidestPercentage(int places) { return PercentageText(1, places); }

}  // namespace solibre::toolkit::detail
