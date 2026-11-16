// The order of drawing, presenting and writing the frame times (R29, R30):
// what the loop does after each event. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_PUMP_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_PUMP_H_

#include <cstddef>
#include <optional>

#include "frame_stats.h"
#include "session.h"

namespace solibre::display {

/// What the pump pumps (R36, R44's timer): the core's model, which says
/// whether it wants a frame, builds one, is told when a buffer now holds the
/// current state, is given the time when the timer fires and says when it
/// next needs the timer.
class FrameSource {
 public:
  FrameSource() = default;
  FrameSource(const FrameSource &) = delete;
  FrameSource &operator=(const FrameSource &) = delete;
  FrameSource(FrameSource &&) = delete;
  FrameSource &operator=(FrameSource &&) = delete;
  virtual ~FrameSource() = default;

  [[nodiscard]] virtual bool WantsFrame() const = 0;
  [[nodiscard]] virtual Frame BuildFrame(std::size_t buffer) = 0;
  virtual void FrameShown(std::size_t buffer) = 0;
  virtual void OnTime(FrameStats::Millis now) = 0;
  /// The earliest time it needs `OnTime`, if any is pending.
  [[nodiscard]] virtual std::optional<FrameStats::Millis> NextDeadline()
      const = 0;
};

/// What the loop does next.
struct PumpStep {
  /// Build a frame into this buffer, render it, present it, and then tell
  /// `AfterPresent`.
  std::optional<std::size_t> draw;
  /// Write the frame times now, and then tell `FrameStats::Attempted`.
  bool write_stats = false;
  /// Arm the one-shot timer for this time: the earlier of the source's next
  /// deadline and the stats' next write. Nothing leaves the timer as it is.
  std::optional<FrameStats::Millis> timer;
};

/// Decides, from the source and the stats, when to draw and when to write.
/// It draws only when the source wants a frame and no flip is pending, so the
/// buffer on screen is never drawn into, and into the two buffers in turn.
class FramePump {
 public:
  FramePump(FrameSource &source, FrameStats &stats)
      : source_(&source), stats_(&stats) {}

  /// After input was given to the source.
  [[nodiscard]] PumpStep AfterInput(FrameStats::Millis now) const;

  /// After the kernel's flip event: the buffer shown is now the one on screen.
  [[nodiscard]] PumpStep AfterFlip(FrameStats::Millis now);

  /// After the timer fired: the source is given the time first, so that what
  /// it changes is drawn as after input.
  [[nodiscard]] PumpStep AfterTimer(FrameStats::Millis now);

  /// After the frame times were written, and `FrameStats::Attempted` told.
  [[nodiscard]] PumpStep AfterWrite(FrameStats::Millis now) const;

  /// After a frame drawn into `buffer`, of `full` kind and `milliseconds`
  /// from the start of drawing to the kernel's accepting it, was presented.
  [[nodiscard]] PumpStep AfterPresent(std::size_t buffer, bool full,
                                      double milliseconds,
                                      FrameStats::Millis now);

 private:
  [[nodiscard]] std::optional<std::size_t> NextDraw() const;
  [[nodiscard]] std::optional<FrameStats::Millis> NextTimer(
      FrameStats::Millis now) const;

  FrameSource *source_;
  FrameStats *stats_;
  bool flip_pending_ = false;
  /// `Screen::Start` shows buffer 0, cleared, so the first frame is buffer 1.
  std::size_t next_buffer_ = 1;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_PUMP_H_
