// A number field's value, range and typed text.
#include "number_field_model.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>

#include "decimals.h"

namespace solibre::toolkit::detail {

namespace {

// The most places a number field shows, and the farthest from 0 its numbers go.
constexpr int kMostPlaces = 6;
constexpr double kFarthest = 1'000'000'000;

// Whether `value` is finite and no farther from 0 than a limit may be.
bool IsWithin(double value) {
  return std::isfinite(value) && std::abs(value) <= kFarthest;
}

}  // namespace

std::expected<void, Error> NumberFieldModel::SetRange(double least,
                                                      double greatest,
                                                      double step, int places) {
  // The places are checked first: only valid ones can round.
  if (places < 0 || places > kMostPlaces || !IsWithin(least) ||
      !IsWithin(greatest) || !std::isfinite(step) || step > kFarthest) {
    return std::unexpected(Error::kOutOfRange);
  }
  const Decimal low = RoundTo(least, places);
  const Decimal high = RoundTo(greatest, places);
  const Decimal by = RoundTo(step, places);
  if (low.count > high.count || by.count <= 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  least_ = low;
  greatest_ = high;
  step_ = by;
  value_ = RoundTo(ValueOf(value_), places);
  value_.count = std::clamp(value_.count, least_.count, greatest_.count);
  typed_.reset();
  return {};
}

std::expected<void, Error> NumberFieldModel::SetValue(double value) {
  const Decimal rounded = RoundTo(value, value_.places);
  if (!std::isfinite(value) || rounded.count < least_.count ||
      rounded.count > greatest_.count) {
    return std::unexpected(Error::kOutOfRange);
  }
  value_ = rounded;
  typed_.reset();
  return {};
}

double NumberFieldModel::Value() const { return ValueOf(Read()); }

std::string NumberFieldModel::Text() const {
  return typed_ ? *typed_ : TextOf(value_);
}

void NumberFieldModel::Typed(std::string text) { typed_ = std::move(text); }

Decimal NumberFieldModel::Read() const {
  std::optional<Decimal> number =
      typed_ ? ParseDecimal(*typed_, value_.places) : std::nullopt;
  if (!number) {
    return value_;
  }
  number->count = std::clamp(number->count, least_.count, greatest_.count);
  return *number;
}

bool NumberFieldModel::Commit() {
  const Decimal before = value_;
  value_ = Read();
  typed_.reset();
  return value_ != before;
}

bool NumberFieldModel::Step(StepDirection direction) {
  const Decimal before = value_;
  [[maybe_unused]] const bool committed = Commit();
  // Counts stay far inside their type, so a step can't overflow one.
  const std::int64_t by =
      direction == StepDirection::kUp ? step_.count : -step_.count;
  value_.count = std::clamp(value_.count + by, least_.count, greatest_.count);
  return value_ != before;
}

bool NumberFieldModel::CanStep(StepDirection direction) const {
  return direction == StepDirection::kUp ? Read().count < greatest_.count
                                         : Read().count > least_.count;
}

}  // namespace solibre::toolkit::detail
