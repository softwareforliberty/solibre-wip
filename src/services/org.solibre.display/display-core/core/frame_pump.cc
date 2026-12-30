#include "frame_pump.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "frame_stats.h"
#include "session.h"

namespace solibre::display {

std::optional<std::size_t> FramePump::NextDraw() const {
  if (flip_pending_ || !source_->WantsFrame()) {
    return std::nullopt;
  }
  return next_buffer_;
}

std::optional<FrameStats::Millis> FramePump::NextTimer(
    FrameStats::Millis now) const {
  const std::optional<FrameStats::Millis> deadline = source_->NextDeadline();
  const std::optional<FrameStats::Millis> write = stats_->NextWrite(now);
  if (deadline && write) {
    return std::min(*deadline, *write);
  }
  return deadline ? deadline : write;
}

PumpStep FramePump::AfterInput(FrameStats::Millis now) const {
  return {.draw = NextDraw(), .write_stats = false, .timer = NextTimer(now)};
}

PumpStep FramePump::AfterFlip(FrameStats::Millis now) {
  flip_pending_ = false;
  return {.draw = NextDraw(), .write_stats = false, .timer = NextTimer(now)};
}

PumpStep FramePump::AfterTimer(FrameStats::Millis now) {
  source_->OnTime(now);
  const std::optional<FrameStats::Millis> due = stats_->NextWrite(now);
  if (due && *due <= now) {
    return {.draw = NextDraw(), .write_stats = true, .timer = std::nullopt};
  }
  return {.draw = NextDraw(), .write_stats = false, .timer = NextTimer(now)};
}

PumpStep FramePump::AfterWrite(FrameStats::Millis now) const {
  return {.draw = std::nullopt, .write_stats = false, .timer = NextTimer(now)};
}

PumpStep FramePump::AfterPresent(std::size_t buffer, bool full,
                                 double milliseconds, FrameStats::Millis now) {
  stats_->Record(full, milliseconds);
  source_->FrameShown(buffer);
  flip_pending_ = true;
  next_buffer_ = buffer == Session::kBuffers - 1 ? 0 : buffer + 1;
  return {.draw = std::nullopt, .write_stats = false, .timer = NextTimer(now)};
}

}  // namespace solibre::display
