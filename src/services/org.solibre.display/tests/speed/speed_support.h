// What the speed programs share: durations, the 95th percentile, repeated
// timings, the failing limit and the figure's line, a reproducible stream of
// numbers, and the texts they time.
#ifndef SRC_SERVICES_ORG_SOLIBRE_DISPLAY_TESTS_SPEED_SPEED_SUPPORT_H_
#define SRC_SERVICES_ORG_SOLIBRE_DISPLAY_TESTS_SPEED_SPEED_SUPPORT_H_

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// The numbers are the generator's constants and the texts' sizes.
// The timing is passive data with a helper, as the spec words it.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace solibre::display::testing::speed {

using Clock = std::chrono::steady_clock;

inline constexpr std::size_t kMiB = std::size_t{1} << 20;
/// The longest paragraph of the prose but for the one long paragraph.
inline constexpr std::size_t kMostParagraph = 4096;

inline double Milliseconds(Clock::duration span) {
  return std::chrono::duration<double, std::milli>(span).count();
}

/// The 95th percentile of `samples`, nearest rank.
inline double P95(std::vector<double> samples) {
  std::ranges::sort(samples);
  const auto rank = static_cast<std::size_t>(
      std::ceil(0.95 * static_cast<double>(samples.size())));
  return samples.at(std::max<std::size_t>(rank, 1) - 1);
}

/// Ends the run when a measurement went wrong, as no figure of it is one.
inline void Check(bool holds) {
  if (!holds) {
    std::fputs("speed: the measurement went wrong\n", stderr);
    std::exit(2);
  }
}

/// A reproducible stream of numbers.
class Numbers {
 public:
  std::uint32_t Next() {
    state_ = state_ * 6364136223846793005ULL + 1442695040888963407ULL;
    return static_cast<std::uint32_t>(state_ >> 33);
  }

 private:
  std::uint64_t state_ = 12345;
};

/// Words of one to ten letters, `bytes` of them, ending in a line feed.
inline void AppendParagraph(std::string &text, std::size_t bytes,
                            Numbers &numbers) {
  const std::size_t stop = text.size() + bytes - 1;
  while (text.size() < stop) {
    const std::size_t length = numbers.Next() % 10 + 1;
    for (std::size_t i = 0; i < length && text.size() < stop; ++i) {
      text.push_back(static_cast<char>('a' + numbers.Next() % 26));
    }
    if (text.size() < stop) {
      text.push_back(' ');
    }
  }
  text.push_back('\n');
}

/// `total` bytes of prose in paragraphs of up to 4 KiB, but for one of
/// `long_paragraph` bytes where `long_at` bytes of text come before it.
inline std::string Prose(std::size_t total, std::size_t long_paragraph,
                         std::size_t long_at) {
  Numbers numbers;
  std::string text;
  text.reserve(total + kMostParagraph);
  while (text.size() < total) {
    if (text.size() >= long_at && text.size() < long_at + kMostParagraph) {
      AppendParagraph(text, long_paragraph, numbers);
    } else {
      AppendParagraph(text, 200 + numbers.Next() % (kMostParagraph - 200),
                      numbers);
    }
  }
  return text;
}

/// `total` bytes of lines of 10 to 60 bytes.
inline std::string ShortLines(std::size_t total) {
  Numbers numbers;
  std::string text;
  text.reserve(total + kMostParagraph);
  while (text.size() < total) {
    AppendParagraph(text, 10 + numbers.Next() % 50, numbers);
  }
  return text;
}

/// How many times a repeated figure is timed after its warm-up (R5).
inline constexpr std::size_t kRuns = 5;

/// A figure timed once as a warm-up and `kRuns` more times.
struct RepeatedTiming {
  double warm_up_ms = 0.0;
  std::array<double, kRuns> runs_ms{};

  /// The fastest run: the figure.
  [[nodiscard]] double Value() const { return std::ranges::min(runs_ms); }
};

/// Calls `run` once as the warm-up and then `kRuns` times, each call giving
/// its duration in milliseconds.
inline RepeatedTiming Repeat(const std::function<double()> &run) {
  RepeatedTiming timing{.warm_up_ms = run(), .runs_ms = {}};
  for (double &run_ms : timing.runs_ms) {
    run_ms = run();
  }
  return timing;
}

/// The runs line (R7), as `ReportRuns` prints it.
inline std::string RunsLine(std::string_view program, std::string_view what,
                            const RepeatedTiming &timing) {
  std::string runs;
  for (const double run_ms : timing.runs_ms) {
    runs += std::format("{}{:.2f}", runs.empty() ? "" : ", ", run_ms);
  }
  return std::format("{}: {} warm-up {:.2f} ms, runs {} ms", program, what,
                     timing.warm_up_ms, runs);
}

/// Prints the runs line of a repeated figure, before its figure line.
inline void ReportRuns(std::string_view program, std::string_view what,
                       const RepeatedTiming &timing) {
  std::puts(RunsLine(program, what, timing).c_str());
}

/// A figure fails only above its target times this (steadier-speed-checks R9).
inline constexpr double kHeadroom = 1.10;

/// The value above which a figure with `target_ms` fails.
constexpr double FailingLimit(double target_ms) {
  return target_ms * kHeadroom;
}

/// The figure's line (R10), as `ReportFigure` prints it.
inline std::string FigureLine(std::string_view program, std::string_view what,
                              double value_ms, double target_ms) {
  const char *suffix = "";
  if (value_ms > FailingLimit(target_ms)) {
    suffix = " OVER";
  } else if (value_ms > target_ms) {
    suffix = " over target";
  }
  return std::format("{}: {} {:.2f} ms (target {:.2f} ms, limit {:.2f} ms){}",
                     program, what, value_ms, target_ms,
                     FailingLimit(target_ms), suffix);
}

/// Prints the figure's line, and is true when the figure fails.
inline bool ReportFigure(std::string_view program, std::string_view what,
                         double value_ms, double target_ms) {
  std::puts(FigureLine(program, what, value_ms, target_ms).c_str());
  return value_ms > FailingLimit(target_ms);
}

}  // namespace solibre::display::testing::speed
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)

#endif  // SRC_SERVICES_ORG_SOLIBRE_DISPLAY_TESTS_SPEED_SPEED_SUPPORT_H_
