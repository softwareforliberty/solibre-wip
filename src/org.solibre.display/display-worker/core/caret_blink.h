// A focused field's or area's caret blink (toolkit-demo R28, R46): shown for
// 500 ms and hidden for 500 ms in turn from the focus, and shown for good
// 10 seconds after the last event. Shared by fields and text areas. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CARET_BLINK_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CARET_BLINK_H_

#include <cstdint>
#include <optional>

namespace solibre::display {

/// R28's caret: shown for 500 ms and hidden for 500 ms in turn, and shown for
/// good this long after the last event.
inline constexpr std::int64_t kCaretHalfPeriod = 500'000;
inline constexpr std::int64_t kCaretSettles = 10'000'000;

class CaretBlink {
 public:
  /// The control took the focus at `now` (microseconds), or its window took
  /// keyboard focus: the caret starts shown.
  void TakeFocus(std::int64_t now);

  /// A key or pointer event of the window at `now`.
  void Touch(std::int64_t now);

  /// Whether the caret is shown at `now`: nothing without keyboard focus
  /// (`focused`).
  [[nodiscard]] bool Shown(std::int64_t now, bool focused) const;

  /// When the caret next changes, after `now`, while it blinks; nothing when
  /// it does not.
  [[nodiscard]] std::optional<std::int64_t> NextChange(std::int64_t now,
                                                       bool focused) const;

 private:
  std::int64_t focus_time_ = 0;
  std::int64_t event_time_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CARET_BLINK_H_
