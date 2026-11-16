// The worker's buffers (R26, R33): each is a sealed memfd the worker draws
// into and the core reads, made and kept here from `MakeBuffer` to
// `DropBuffer`, and sent to the core only when asked.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_BUFFERS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_BUFFERS_H_

#include <expected>
#include <map>

#include "core/scene_tree.h"
#include "core/window_buffers.h"
#include "drawing/draw_list.h"
#include "shared/sealed.h"
#include "sys/core_channel.h"

namespace solibre::display {

class Buffers {
 public:
  explicit Buffers(CoreChannel &core) : core_(&core) {}

  /// Makes a sealed buffer of the size in device pixels, with an id no buffer
  /// held has; the errno when the memfd can't be made or mapped.
  [[nodiscard]] std::expected<BufferId, int> Make(int width, int height);

  /// Sends `buffer` for the window with the memfd, on the core's current
  /// channel. Nothing for an id this doesn't hold.
  void Send(BufferId id, WindowId window);

  /// Closes the buffer's descriptor and mapping.
  void Drop(BufferId id);

  /// The pixels to draw into, or null for an id this doesn't hold. Valid until
  /// the buffer is dropped.
  [[nodiscard]] PixelTarget *Target(BufferId id);

 private:
  struct Held {
    SealedBuffer memory;
    PixelTarget target;
  };

  CoreChannel *core_;
  std::map<BufferId, Held> held_;
  BufferId next_ = 1;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_BUFFERS_H_
