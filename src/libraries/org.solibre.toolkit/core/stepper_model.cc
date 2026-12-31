#include "stepper_model.h"

#include <algorithm>
#include <cmath>
#include <expected>
#include <string>

#include <solibre/toolkit/error.h>

#include "decimals.h"

namespace solibre::toolkit::detail {

namespace {

// The most places a stepper shows, and the farthest from 0 its numbers go.
constexpr int kMostPlaces = 6;
constexpr double kFarthest = 1'000'000'000;

// Whether `value` is finite and no farther from 0 than a limit may be.
bool IsWithin(double value) {
  return std::isfinite(value) && std::abs(value) <= kFarthest;
}

}  // namespace

std::expected<void, Error> StepperModel::SetRange(double least, double greatest,
                                                  double step, int places) {
  // The places are checked first: only valid ones can round.
  if (places < 0 || places > kMostPlaces || !IsWithin(least) ||
      !IsWithin(greatest) || !std::isfinite(step) || step > kFarthest) {
    return std::unexpected(Error::kOutOfRange);
  }
  const Decimal low = RoundTo(least, places);
  const Decimal high = RoundTo(greatest, places);
  if (low.count > high.count || RoundTo(step, places).count <= 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  least_ = low;
  greatest_ = high;
  value_ = RoundTo(ValueOf(value_), places);
  value_.count = std::clamp(value_.count, least_.count, greatest_.count);
  return {};
}

std::expected<void, Error> StepperModel::SetValue(double value) {
  const Decimal rounded = RoundTo(value, value_.places);
  if (!std::isfinite(value) || rounded.count < least_.count ||
      rounded.count > greatest_.count) {
    return std::unexpected(Error::kOutOfRange);
  }
  value_ = rounded;
  return {};
}

double StepperModel::Value() const { return ValueOf(value_); }

std::string StepperModel::Text() const { return TextOf(value_); }

}  // namespace solibre::toolkit::detail
