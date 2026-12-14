#include "aside.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solibre::config {

namespace {

constexpr std::string_view kMarker = ".broken-";
constexpr std::int64_t kSecondsPerDay = 86400;
constexpr std::int64_t kSecondsPerHour = 3600;
constexpr std::int64_t kSecondsPerMinute = 60;
// `YYYYMMDDTHHMMSSZ`: its length, where its `T` is, and the digits after it.
constexpr std::size_t kStampBytes = 16;
constexpr std::size_t kTPosition = 8;
constexpr std::size_t kTimeDigits = 6;

// A year, month and day.
struct Date {
  std::int64_t year = 0;
  unsigned month = 0;
  unsigned day = 0;
};

// The UTC date of a day count since 1970-01-01, by the proleptic Gregorian
// calendar's 400-year eras. The numbers are the calendar's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
Date DateOfDays(std::int64_t days) {
  constexpr std::int64_t kDaysFromEpochToEraStart = 719468;
  constexpr std::int64_t kDaysPerEra = 146097;
  const std::int64_t shifted = days + kDaysFromEpochToEraStart;
  const std::int64_t era =
      (shifted >= 0 ? shifted : shifted - (kDaysPerEra - 1)) / kDaysPerEra;
  const auto day_of_era = static_cast<unsigned>(shifted - era * kDaysPerEra);
  const unsigned year_of_era = (day_of_era - day_of_era / 1460 +
                                day_of_era / 36524 - day_of_era / 146096) /
                               365;
  const unsigned day_of_year =
      day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  const unsigned month_from_march = (5 * day_of_year + 2) / 153;
  Date date;
  date.day = day_of_year - (153 * month_from_march + 2) / 5 + 1;
  date.month =
      month_from_march < 10 ? month_from_march + 3 : month_from_march - 9;
  date.year = static_cast<std::int64_t>(year_of_era) + era * 400 +
              (date.month <= 2 ? 1 : 0);
  return date;
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// A number in decimal, with zeros in front to `width` digits.
std::string Padded(std::int64_t value, std::size_t width) {
  const std::string digits = std::to_string(value);
  return std::string(width > digits.size() ? width - digits.size() : 0, '0') +
         digits;
}

// `YYYYMMDDTHHMMSSZ` of a UTC time.
std::string Stamp(std::int64_t utc_seconds) {
  std::int64_t days = utc_seconds / kSecondsPerDay;
  std::int64_t rest = utc_seconds % kSecondsPerDay;
  if (rest < 0) {
    rest += kSecondsPerDay;
    --days;
  }
  const Date date = DateOfDays(days);
  constexpr std::size_t kYearDigits = 4;
  constexpr std::size_t kPairDigits = 2;
  return Padded(date.year, kYearDigits) + Padded(date.month, kPairDigits) +
         Padded(date.day, kPairDigits) + "T" +
         Padded(rest / kSecondsPerHour, kPairDigits) +
         Padded((rest % kSecondsPerHour) / kSecondsPerMinute, kPairDigits) +
         Padded(rest % kSecondsPerMinute, kPairDigits) + "Z";
}

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

bool IsStamp(std::string_view text) {
  if (text.size() != kStampBytes || text[kTPosition] != 'T' ||
      text.back() != 'Z') {
    return false;
  }
  return std::ranges::all_of(text.substr(0, kTPosition), IsDigit) &&
         std::ranges::all_of(text.substr(kTPosition + 1, kTimeDigits), IsDigit);
}

// A copy's place in time: its stamp, then its number (1 when it has none),
// compared as a number whatever its length.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Age {
  std::string stamp;
  std::string number = "1";

  bool operator<(const Age &other) const {
    if (stamp != other.stamp) {
      return stamp < other.stamp;
    }
    if (number.size() != other.number.size()) {
      return number.size() < other.number.size();
    }
    return number < other.number;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The `n` of a stamp's `-n` tail: 2 or more, written without leading zeros.
std::optional<std::string> NumberAfter(std::string_view tail) {
  if (tail.empty() || tail.front() != '-') {
    return std::nullopt;
  }
  tail.remove_prefix(1);
  const bool plain_number = !tail.empty() && tail.front() != '0' &&
                            std::ranges::all_of(tail, IsDigit);
  if (!plain_number || tail == "1") {
    return std::nullopt;
  }
  return std::string(tail);
}

// The age of `entry` when it is a moved-aside copy of `name`, by its exact
// shape: the stamp, then nothing or `-n` for an `n` of 2 or more.
std::optional<Age> AgeOf(std::string_view name, std::string_view entry) {
  if (!entry.starts_with(name)) {
    return std::nullopt;
  }
  entry.remove_prefix(name.size());
  if (!entry.starts_with(kMarker)) {
    return std::nullopt;
  }
  entry.remove_prefix(kMarker.size());
  if (entry.size() < kStampBytes || !IsStamp(entry.substr(0, kStampBytes))) {
    return std::nullopt;
  }
  Age age;
  age.stamp = std::string(entry.substr(0, kStampBytes));
  entry.remove_prefix(kStampBytes);
  if (entry.empty()) {
    return age;
  }
  std::optional<std::string> number = NumberAfter(entry);
  if (!number.has_value()) {
    return std::nullopt;
  }
  age.number = std::move(*number);
  return age;
}

// `number` plus one, both as decimal text of any length.
std::string Successor(std::string number) {
  std::size_t place = number.size();
  while (place > 0 && number[place - 1] == '9') {
    number[--place] = '0';
  }
  if (place == 0) {
    return "1" + number;
  }
  ++number[place - 1];
  return number;
}

}  // namespace

std::string AsideName(std::string_view name, std::int64_t utc_seconds,
                      const std::set<std::string> &taken) {
  const std::string stamp = Stamp(utc_seconds);
  const std::string base = std::string(name) + std::string(kMarker) + stamp;
  // One past the highest number a copy of the same second has, so that a
  // number freed by Prune is never used again and the names keep their order
  // in time.
  std::optional<Age> highest;
  for (const std::string &entry : taken) {
    const std::optional<Age> age = AgeOf(name, entry);
    if (age.has_value() && age->stamp == stamp &&
        (!highest.has_value() || *highest < *age)) {
      highest = age;
    }
  }
  return highest.has_value() ? base + "-" + Successor(highest->number) : base;
}

std::vector<std::string> Prune(std::string_view name,
                               const std::vector<std::string> &entries) {
  std::vector<std::pair<Age, std::string>> copies;
  for (const std::string &entry : entries) {
    if (std::optional<Age> age = AgeOf(name, entry)) {
      copies.emplace_back(std::move(*age), entry);
    }
  }
  // Newest first.
  std::ranges::sort(
      copies, [](const auto &a, const auto &b) { return b.first < a.first; });
  std::vector<std::string> removed;
  for (std::size_t i = kKeptAside; i < copies.size(); ++i) {
    removed.push_back(std::move(copies[i].second));
  }
  return removed;
}

}  // namespace solibre::config
