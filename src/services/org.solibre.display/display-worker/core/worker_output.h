// The port the worker's pure layers have their effects through: what they
// cannot do themselves because it maps memory, makes a buffer or sends on a
// socket. The edge implements it; the tests fake it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_OUTPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_OUTPUT_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/text_rope.h"
#include "scene_tree.h"
#include "window_buffers.h"

namespace solibre::display {

/// What the worker sends the core, less `buffer`, which `SendBuffer` sends
/// with its memfd.
using ToCoreMessage =
    std::variant<protocol::worker::Hello, protocol::worker::Synced,
                 protocol::worker::Window, protocol::worker::WindowGone,
                 protocol::worker::Frame, protocol::worker::AppGone,
                 protocol::worker::NotResponding, protocol::worker::Responding,
                 protocol::worker::Cursor, protocol::worker::Resized,
                 protocol::worker::MenusBegin, protocol::worker::Menu,
                 protocol::worker::MenusEnd, protocol::worker::Activate,
                 protocol::worker::QuitApp, protocol::worker::OpenSettings,
                 protocol::worker::Pick, protocol::worker::RaiseWindow,
                 protocol::worker::OpenDocument, protocol::worker::WindowTitle,
                 protocol::worker::SetVariant, protocol::worker::OpenAbout>;

class WorkerOutput {
 public:
  WorkerOutput() = default;
  WorkerOutput(const WorkerOutput &) = delete;
  WorkerOutput &operator=(const WorkerOutput &) = delete;
  WorkerOutput(WorkerOutput &&) = delete;
  WorkerOutput &operator=(WorkerOutput &&) = delete;
  virtual ~WorkerOutput() = default;

  /// Sends to the core on its current channel; a message that can't be sent
  /// is dropped, and the loop learns the channel is lost. Whether the
  /// channel took the message: false only for a message of a menu set
  /// that found the channel full, which is not waited for, so the worker
  /// sends the whole set again later (desktop R22). Every other message
  /// waits for room (R6) and is taken, so its answer is ignored. A message
  /// the encoder refuses is not sent, and its problem is the error, which
  /// the port has already written to standard error (debug-popup-kills-worker
  /// R6); sending it again would be refused again.
  virtual std::expected<bool, std::string> ToCore(
      const ToCoreMessage &message) = 0;
  /// Sends to the app, and whether the connection took the message: false
  /// only when it is full (`AppOutbox` decides what is then kept or dropped,
  /// R6).
  [[nodiscard]] virtual bool ToApp(
      const protocol::app::FromWorker &message) = 0;

  /// Sends an `area-edited` whose `text-memfd` is borrowed, which its
  /// receive form can't lend: the same as the other `ToApp`. The sender
  /// still owns the descriptor.
  [[nodiscard]] virtual bool ToApp(
      const protocol::app::AreaEditedOut &message) = 0;
  /// A memfd holding the rope's text, sealed against writing and written
  /// chunk by chunk without joining them; the `errno` when it can't be made.
  [[nodiscard]] virtual std::expected<protocol::app::Memfd, int> SealAreaText(
      const scene::TextRope &text) = 0;

  /// The text of the core's `theme` buffer: R6's checks through `MapSealed`,
  /// the write seal required (R28), then the bytes copied out. The problem
  /// when the memfd isn't one the core may send.
  [[nodiscard]] virtual std::expected<std::string, std::string> MapText(
      protocol::worker::Memfd &&text) = 0;
  /// A `set-surface`'s pixels: the same checks, then the rows copied out
  /// with no padding.
  [[nodiscard]] virtual std::expected<SurfacePixels, std::string> MapPixels(
      protocol::app::Memfd &&pixels, int width, int height, int stride) = 0;

  /// A `set-area-text`'s text: the same checks as `MapText`, the write seal
  /// required, but the memfd is mapped where it is and no byte is copied. A
  /// memfd of no bytes gives an empty text.
  [[nodiscard]] virtual std::expected<MappedText, std::string> MapAreaText(
      protocol::app::Memfd &&text) = 0;

  /// Opens the theme's fonts, from the descriptors in `FontFiles` order, at
  /// the scale; the problem to print as the core's.
  [[nodiscard]] virtual std::expected<void, std::string> UseTheme(
      const Theme &theme, double scale, std::vector<kit::UniqueFd> &&fonts) = 0;
  /// Sends the app the theme `UseTheme` last took, as a `text-theme` holding
  /// `text` and one `text-font` for each font file, so the toolkit lays text
  /// out as the worker does (file-tracking R44). Whether the connection took
  /// them: false when it is full or the text can't be sealed.
  [[nodiscard]] virtual bool SendTheme(std::string_view text,
                                       protocol::app::ThemeVariant variant) = 0;
  /// The shaper of the fonts `UseTheme` opened.
  [[nodiscard]] virtual TextShaper &Shaper() = 0;

  /// Makes a sealed buffer of that size in device pixels, which the core
  /// doesn't know yet, or the errno.
  [[nodiscard]] virtual std::expected<BufferId, int> MakeBuffer(int width,
                                                                int height) = 0;
  /// Sends the buffer to the core as `buffer` for the window, on its current
  /// channel.
  virtual void SendBuffer(BufferId buffer, WindowId window) = 0;
  /// Closes the buffer's descriptor and mapping.
  virtual void DropBuffer(BufferId buffer) = 0;
  /// Draws the list into the buffer, inside the region.
  virtual void Draw(BufferId buffer, const DrawList &list,
                    const Region &region) = 0;
  /// The monotonic time, in microseconds, which stamps each `frame`'s
  /// `draw-time`.
  [[nodiscard]] virtual std::int64_t Now() = 0;
  /// Ends the worker with the status.
  virtual void Exit(int status) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_OUTPUT_H_
