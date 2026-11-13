// The order of drawing, presenting and writing the frame times (R29, R30):
// what the loop does after each event. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_PUMP_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_PUMP_H_

#include <cstddef>
#include <optional>

#include "frame_stats.h"
#include "session.h"

namespace solibre::display {

/// What the loop does next.
struct PumpStep {
  /// Build a frame into this buffer, render it, present it, and then tell
  /// `AfterPresent`.
  std::optional<std::size_t> draw;
  /// Write the frame times now, and then tell `FrameStats::Attempted`.
  bool write_stats = false;
  /// Arm the one-shot timer for this time. Nothing leaves the timer as it
  /// is.
  std::optional<FrameStats::Millis> timer;
};

/// Decides, from the session and the stats, when to draw and when to write.
/// It draws only when the session wants a frame and no flip is pending, so the
/// buffer on screen is never drawn into, and into the two buffers in turn.
class FramePump {
 public:
  FramePump(Session &session, FrameStats &stats)
      : session_(&session), stats_(&stats) {}

  /// After input was given to the session.
  [[nodiscard]] PumpStep AfterInput() const;

  /// After the kernel's flip event: the buffer shown is now the one on screen.
  [[nodiscard]] PumpStep AfterFlip(FrameStats::Millis now);

  /// After the timer fired.
  [[nodiscard]] PumpStep AfterTimer(FrameStats::Millis now) const;

  /// After a frame drawn into `buffer`, of `full` kind and `milliseconds`
  /// from the start of drawing to the kernel's accepting it, was presented.
  [[nodiscard]] PumpStep AfterPresent(std::size_t buffer, bool full,
                                      double milliseconds,
                                      FrameStats::Millis now);

 private:
  [[nodiscard]] std::optional<std::size_t> NextDraw() const;

  Session *session_;
  FrameStats *stats_;
  bool flip_pending_ = false;
  /// `Screen::Start` shows buffer 0, cleared, so the first frame is buffer 1.
  std::size_t next_buffer_ = 1;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_PUMP_H_
