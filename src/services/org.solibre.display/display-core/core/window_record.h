// The window record (R43, Window record): one line for each window, bottom to
// top, and when it is next written. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOW_RECORD_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOW_RECORD_H_

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "windows.h"

namespace solibre::display {

class WindowRecord {
 public:
  /// A time is monotonic milliseconds.
  using Millis = std::int64_t;

  /// The least time between one attempt to write the record and the next.
  static constexpr Millis kWriteInterval = 1000;

  /// The pid of the window's worker, or 0 while it has none.
  using PidOf = std::function<std::int32_t(const Window &)>;

  /// The record's lines, `<worker pid> <window id> <x> <y> <width> <height>
  /// <focused> <state> <input> <settled> <title>`, with the numbers in device
  /// pixels at `scale` (not the two counts, steadier-speed-checks R20) and
  /// control bytes in the title escaped as `\xNN`. The state is
  /// `unresponsive` for a window marked so, else `not-responding` when
  /// `not_responding` says its worker's app is (toolkit-demo R48; none reads
  /// as no), else `ok`.
  [[nodiscard]] static std::string Text(
      const WindowStack &stack, const PidOf &pid_of, double scale,
      const WindowPredicate &not_responding = nullptr);

  /// A window's place, stacking, focus or state changed.
  void Changed() { pending_ = true; }

  /// Notes that a write was tried at `now`, whether it worked. A failed write
  /// leaves the change waiting.
  void Attempted(Millis now, bool written);

  /// When the record is next to be written, not before `now`: at once for the
  /// first write, else 1 second after the last attempt, so a change that comes
  /// while one waits never puts it back. Nothing while no change waits.
  [[nodiscard]] std::optional<Millis> NextWrite(Millis now) const;

 private:
  bool pending_ = false;
  std::optional<Millis> last_attempt_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOW_RECORD_H_
