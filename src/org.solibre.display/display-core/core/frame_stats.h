// The frame times kept since the core started, their text, and when that
// text is next written (R31). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_STATS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_STATS_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace solibre::display {

class FrameStats {
 public:
  /// A time is monotonic milliseconds.
  using Millis = std::int64_t;

  /// The least time between one attempt to write the text and the next.
  static constexpr Millis kWriteInterval = 1000;

  /// Counts a frame of `milliseconds`, rounded to tenths of a millisecond,
  /// and notes that a frame is waiting to be written.
  void Record(bool full, double milliseconds);

  /// Counts a frame a worker drew in `microseconds` (its `draw-time`),
  /// full or partial as the core classified it. A time over the longest a
  /// `frame` may say (10,000,000) counts as that, so the counts stay bounded.
  void RecordWorker(bool full, std::uint32_t microseconds);

  /// The four lines of `core/frame-times`: the core's frames, then the
  /// workers'.
  [[nodiscard]] std::string Text() const;

  /// Notes that a write of the text was tried at `now`, whether it worked.
  /// A failed write leaves the frames waiting.
  void Attempted(Millis now, bool written);

  /// When the text is next to be written, which is not before `now`: at
  /// once for the first write, else 1 second after the last attempt. Nothing
  /// while every frame drawn has been written.
  [[nodiscard]] std::optional<Millis> NextWrite(Millis now) const;

 private:
  /// Frames by their time in tenths of a millisecond.
  using Counts = std::map<std::int64_t, std::uint64_t>;

  static std::string Line(const char *name, const Counts &counts);

  Counts partial_;
  Counts full_;
  Counts worker_partial_;
  Counts worker_full_;
  bool unwritten_ = false;
  std::optional<Millis> last_attempt_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FRAME_STATS_H_
