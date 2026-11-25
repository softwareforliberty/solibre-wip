// What the worker sends its app, in order, when the app's connection may be
// full (R34, R42, R47, R48; scene-workers R6): the messages the connection
// takes go at once, and while it can't take them, the newest `edited` of each
// field, `rows-wanted` of each list and `resized` of each window, and one due
// `ping`, are kept, and all others dropped. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "protocol/app.h"
#include "worker_output.h"

namespace solibre::display {

class AppOutbox {
 public:
  /// An outbox over `output`, which outlives it.
  explicit AppOutbox(WorkerOutput &output) : output_(&output) {}

  /// Sends `message`, which is not a `ping`, after every message kept before
  /// it. A message the connection can't take is kept if it is an `edited`, a
  /// `rows-wanted` or a `resized` (replacing the one kept for the same field,
  /// list or window), and dropped otherwise.
  void Send(const protocol::app::FromWorker &message);

  /// Sends a `ping` after the messages sent or kept so far. The serial when
  /// the connection took it at once; a ping it couldn't take is kept, to be
  /// sent first when the connection can. Only one is ever kept.
  [[nodiscard]] std::optional<std::uint32_t> SendPing(std::uint32_t serial);

  /// Whether the outbox holds anything for the connection to take, so the loop
  /// waits for it to be writable.
  [[nodiscard]] bool WantsWritable() const {
    return ping_.has_value() || !kept_.empty();
  }

  /// The connection can take messages: the kept ping first, then the others
  /// in the order they were kept, until it can't take one. The serial of the
  /// kept ping if it was taken now.
  [[nodiscard]] std::optional<std::uint32_t> OnWritable();

  /// Whether `Send` was given any message since the last call, however it
  /// ended: sent, kept or dropped.
  [[nodiscard]] bool TakeGave();

  /// The app is gone: nothing is kept for it, and nothing more is sent.
  void Close();

 private:
  /// Whether `message` replaces `kept`: the same kind for the same field,
  /// list or window.
  [[nodiscard]] static bool Same(const protocol::app::FromWorker &kept,
                                 const protocol::app::FromWorker &message);
  [[nodiscard]] static bool Keeps(const protocol::app::FromWorker &message);
  void Keep(const protocol::app::FromWorker &message);

  WorkerOutput *output_;
  std::vector<protocol::app::FromWorker> kept_;
  std::optional<std::uint32_t> ping_;
  bool gave_ = false;
  bool closed_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_
