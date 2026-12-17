#include "status_message.h"

#include <chrono>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>

#include "ports.h"

namespace solibre::toolkit::detail {

void StatusMessage::SetText(std::string text) { text_ = std::move(text); }

std::expected<void, Error> StatusMessage::Show(
    std::string text, std::optional<std::chrono::milliseconds> duration,
    TimePoint now) {
  if (duration && (*duration < kShortest || *duration > kLongest)) {
    return std::unexpected(Error::kOutOfRange);
  }
  message_ = std::move(text);
  deadline_ =
      duration ? std::optional<TimePoint>(now + *duration) : std::nullopt;
  return {};
}

void StatusMessage::Clear() {
  message_.reset();
  deadline_.reset();
}

bool StatusMessage::Expire(TimePoint now) {
  if (!deadline_ || now < *deadline_) {
    return false;
  }
  Clear();
  return true;
}

const std::string &StatusMessage::Shown() const {
  return message_ ? *message_ : text_;
}

}  // namespace solibre::toolkit::detail
