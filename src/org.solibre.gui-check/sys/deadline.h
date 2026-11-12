// A point in time that a wait in gui-check ends by.
#ifndef SOLIBRE_GUI_CHECK_SYS_DEADLINE_H_
#define SOLIBRE_GUI_CHECK_SYS_DEADLINE_H_

#include <algorithm>
#include <chrono>

namespace solibre::gui_check {

/// The longest any single wait lasts (the timeout of Cases).
inline constexpr std::chrono::seconds kTimeout{5};

/// A time to wait until.
class Deadline {
 public:
  /// A deadline `duration` from now.
  [[nodiscard]] static Deadline In(std::chrono::milliseconds duration) {
    return Deadline(std::chrono::steady_clock::now() + duration);
  }

  /// The timeout from now.
  [[nodiscard]] static Deadline FromNow() {
    return In(std::chrono::duration_cast<std::chrono::milliseconds>(kTimeout));
  }

  /// The milliseconds left, never negative, for `poll`.
  [[nodiscard]] int RemainingMs() const {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        end_ - std::chrono::steady_clock::now());
    return static_cast<int>(
        std::max<std::chrono::milliseconds::rep>(left.count(), 0));
  }

 private:
  explicit Deadline(std::chrono::steady_clock::time_point end) : end_(end) {}

  std::chrono::steady_clock::time_point end_;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_DEADLINE_H_
