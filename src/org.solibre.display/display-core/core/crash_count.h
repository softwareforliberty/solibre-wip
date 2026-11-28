// The ends of one process that keeps failing (scene-workers R47, desktop
// R33): an end is the one that makes it "keep failing" when it is the fourth
// within 60 seconds of the first of three before it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CRASH_COUNT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CRASH_COUNT_H_

#include <cstddef>
#include <cstdint>
#include <deque>

namespace solibre::display {

class CrashCount {
 public:
  using Millis = std::int64_t;

  /// The ends counted: the last of them one more than a process may have
  /// within the window.
  static constexpr std::size_t kLimit = 4;
  static constexpr Millis kWindow = 60000;

  /// Records an end at `now`, keeping the last four; true when it is the
  /// fourth within 60 seconds of the first of three.
  [[nodiscard]] bool Record(Millis now);

  /// Forgets the ends.
  void Clear() { ends_.clear(); }

 private:
  std::deque<Millis> ends_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CRASH_COUNT_H_
