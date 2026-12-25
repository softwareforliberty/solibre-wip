// What a status bar shows (toolkit-parts R20): its text, or a message in its
// place until it is cleared, replaced or its duration ends. Pure: the time
// comes in as an argument.
#ifndef SOLIBRE_TOOLKIT_CORE_STATUS_MESSAGE_H_
#define SOLIBRE_TOOLKIT_CORE_STATUS_MESSAGE_H_

#include <chrono>
#include <expected>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>

#include "ports.h"

namespace solibre::toolkit::detail {

class StatusMessage {
 public:
  /// The shortest and the longest duration of a message.
  static constexpr std::chrono::milliseconds kShortest{100};
  static constexpr std::chrono::milliseconds kLongest{3'600'000};

  /// Sets the text the bar shows when no message does.
  void SetText(std::string text);
  /// Shows `text` in the text's place from `now`, for `duration` or, with
  /// none, until it is cleared or replaced. `Error::kOutOfRange` for a
  /// duration outside `kShortest` to `kLongest`, changing nothing.
  [[nodiscard]] std::expected<void, Error> Show(
      std::string text, std::optional<std::chrono::milliseconds> duration,
      TimePoint now);
  /// Ends the message, if there is one.
  void Clear();
  /// Ends the message if its duration has passed at `now`; whether it did.
  [[nodiscard]] bool Expire(TimePoint now);

  /// What the bar shows now.
  [[nodiscard]] const std::string &Shown() const;
  /// Whether a message shows now.
  [[nodiscard]] bool HasMessage() const { return message_.has_value(); }
  /// When the message ends, if it has a duration.
  [[nodiscard]] std::optional<TimePoint> Deadline() const { return deadline_; }

 private:
  std::string text_;
  std::optional<std::string> message_;
  std::optional<TimePoint> deadline_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_STATUS_MESSAGE_H_
