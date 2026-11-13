#include "frame_stats.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace solibre::display {
namespace {

constexpr std::int64_t kTenthsPerMillisecond = 10;
constexpr std::uint64_t kMedian = 50;
constexpr std::uint64_t kNinetyFifth = 95;

// A time in tenths, as milliseconds to one decimal place.
std::string Milliseconds(std::int64_t tenths) {
  return std::to_string(tenths / kTenthsPerMillisecond) + "." +
         std::to_string(tenths % kTenthsPerMillisecond);
}

// The time at the nearest rank of `percent` over `total` frames: the one at
// the smallest rank no less than percent of them.
template <typename Counts>
std::int64_t Percentile(const Counts &counts, std::uint64_t total,
                        std::uint64_t percent) {
  const std::uint64_t rank = (percent * total + 99) / 100;
  std::uint64_t seen = 0;
  for (const auto &[tenths, frames] : counts) {
    seen += frames;
    if (seen >= rank) {
      return tenths;
    }
  }
  return 0;
}

}  // namespace

void FrameStats::Record(bool full, double milliseconds) {
  const std::int64_t tenths =
      milliseconds > 0 ? std::llround(milliseconds * kTenthsPerMillisecond) : 0;
  ++(full ? full_ : partial_)[tenths];
  unwritten_ = true;
}

std::string FrameStats::Line(const char *name, const Counts &counts) {
  std::uint64_t total = 0;
  for (const auto &[tenths, frames] : counts) {
    total += frames;
  }
  if (total == 0) {
    return std::string(name) + " 0 0.0 0.0 0.0\n";
  }
  return std::string(name) + " " + std::to_string(total) + " " +
         Milliseconds(Percentile(counts, total, kMedian)) + " " +
         Milliseconds(Percentile(counts, total, kNinetyFifth)) + " " +
         Milliseconds(counts.rbegin()->first) + "\n";
}

std::string FrameStats::Text() const {
  return Line("partial", partial_) + Line("full", full_);
}

void FrameStats::Attempted(Millis now, bool written) {
  last_attempt_ = now;
  if (written) {
    unwritten_ = false;
  }
}

std::optional<FrameStats::Millis> FrameStats::NextWrite(Millis now) const {
  if (!unwritten_) {
    return std::nullopt;
  }
  if (!last_attempt_) {
    return now;
  }
  return std::max(now, *last_attempt_ + kWriteInterval);
}

}  // namespace solibre::display
