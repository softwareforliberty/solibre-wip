// A window's two buffer slots: which are the core's to read (held) and which
// are free to draw into (released), and what each must be told changed
// since it last held a frame (R26, R33). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_BUFFERS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_BUFFERS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "drawing/damage.h"
#include "drawing/geometry.h"

namespace solibre::display {

/// The id the worker gave a buffer in its `buffer` message.
using BufferId = std::uint32_t;

class WindowBuffers {
 public:
  static constexpr std::size_t kSlots = 2;

  /// Slots for buffers of `size` device pixels, with no buffer yet in either,
  /// each wholly damaged.
  explicit WindowBuffers(const PixelRect &size);

  [[nodiscard]] const PixelRect &Size() const { return size_; }

  /// Slot `slot` now has the buffer `id`, released and wholly damaged.
  void Give(std::size_t slot, BufferId id);

  /// The id of the buffer in slot `slot`, 0 when it has none.
  [[nodiscard]] BufferId IdOf(std::size_t slot) const {
    return slots_.at(slot).id;
  }

  /// A slot with a buffer that the core has released or never held, the one
  /// that held a frame longest ago when both are; nothing when it holds both.
  [[nodiscard]] std::optional<std::size_t> Pick() const;

  /// A change that every slot must show.
  void Damage(const Region &change) { damage_.Add(change); }
  /// What slot `slot` must redraw.
  [[nodiscard]] const Region &DamageOf(std::size_t slot) const {
    return damage_.ForBuffer(slot);
  }

  /// How far apart a moving window's frames are held: 16 ms, in microseconds.
  static constexpr std::int64_t kFrameInterval = 16000;

  /// A frame of the window was made at `now` (microseconds).
  void Paced(std::int64_t now) { paced_ = now; }

  /// The time from which the next frame of a moving window may be made (R46);
  /// 0 before the first.
  [[nodiscard]] std::int64_t ReadyAt() const {
    return paced_ == 0 ? 0 : paced_ + kFrameInterval;
  }

  /// The slot was drawn into and its `frame` sent: the core holds it now.
  void Held(std::size_t slot);

  /// The core released the buffer `id`; whether a slot had it held.
  bool Release(BufferId id);

  /// Every buffer is released (the core's channel ended, R33). The retiring
  /// ones, which the core held, are given back to be closed.
  std::vector<BufferId> ReleaseAll();

  /// The window is now `size` (R47): the slots lose their buffers and are
  /// wholly damaged. The buffers the core did not hold are given back, to be
  /// closed at once; the held ones retire until the core releases them.
  std::vector<BufferId> Resize(const PixelRect &size);

  /// The buffers of the old size that the core still holds.
  [[nodiscard]] const std::vector<BufferId> &Retiring() const {
    return retiring_;
  }

  /// The core released a retiring buffer: whether it was one, which the owner
  /// then closes.
  bool Closed(BufferId id);

 private:
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record of one slot.
  struct Slot {
    BufferId id = 0;
    bool held = false;
    /// When the slot last held a frame, counting frames; 0 for never.
    std::uint64_t frame = 0;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  PixelRect size_;
  std::array<Slot, kSlots> slots_;
  std::vector<BufferId> retiring_;
  DamageTracker damage_;
  std::uint64_t frames_ = 0;
  std::int64_t paced_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WINDOW_BUFFERS_H_
