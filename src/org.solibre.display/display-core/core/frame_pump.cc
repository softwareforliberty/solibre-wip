#include "frame_pump.h"

#include <cstddef>
#include <optional>

#include "frame_stats.h"

namespace solibre::display {

std::optional<std::size_t> FramePump::NextDraw() const {
  if (flip_pending_ || !session_->WantsFrame()) {
    return std::nullopt;
  }
  return next_buffer_;
}

PumpStep FramePump::AfterInput() const { return {NextDraw(), false, {}}; }

PumpStep FramePump::AfterFlip(FrameStats::Millis now) {
  flip_pending_ = false;
  return {NextDraw(), false, stats_->NextWrite(now)};
}

PumpStep FramePump::AfterTimer(FrameStats::Millis now) const {
  const std::optional<FrameStats::Millis> due = stats_->NextWrite(now);
  if (due && *due <= now) {
    return {std::nullopt, true, std::nullopt};
  }
  return {std::nullopt, false, due};
}

PumpStep FramePump::AfterPresent(std::size_t buffer, bool full,
                                 double milliseconds, FrameStats::Millis now) {
  stats_->Record(full, milliseconds);
  session_->FrameShown(buffer);
  flip_pending_ = true;
  next_buffer_ = buffer == Session::kBuffers - 1 ? 0 : buffer + 1;
  return {std::nullopt, false, stats_->NextWrite(now)};
}

}  // namespace solibre::display
