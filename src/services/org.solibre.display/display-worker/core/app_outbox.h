// What the worker sends its app, in order, when the app's connection may be
// full (R34, R42, R47, R48; scene-workers R6; text-editor R9, R15, R24): the
// messages the connection takes go at once, and while it can't take them one
// queue holds, in the order they were kept, the newest `edited` of each
// field, `flipped` of each switch, `field-focus` of each field, `rows-wanted`
// of each list and `resized` of each window, the newest `variant`, an app's
// `quit`, `reopen`, `settings`, `picked` and `open` by
// `scene/kept_messages.h`, the newest `area-set` or `area-refused` of each
// text area, every `text-step` in order (at most 4,096, past them a field's
// own replaced by one `cleared`), the newest `cells-set` or `cells-refused` of
// each grid and the grid events in order (a selection move or a pending text
// replacing the one just before it for the grid, at most 4,096 kept), the edits
// of each text area in groups by `AreaEdits`, and for the desktop the newest
// `found-app` and `app-state` of each app, the newest focused set and one
// `dismiss`; all others are dropped. One due `ping` is kept apart and goes
// first. Keeping any message other than an edit ends the groups of edits, so no
// message passes an edit kept before it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "area_edits.h"
#include "protocol/app.h"
#include "scene/area_editor.h"
#include "scene/kept_messages.h"
#include "worker_output.h"

namespace solibre::display {

/// A copy of the message, or none for one that holds a descriptor of its own
/// (`area-edited`'s `text-memfd`), which is sent in its `Out` form and never
/// kept.
[[nodiscard]] std::optional<protocol::app::FromWorker> CopyOf(
    const protocol::app::FromWorker &message);

class AppOutbox {
 public:
  /// An outbox over `output`, which outlives it.
  explicit AppOutbox(WorkerOutput &output) : output_(&output) {}

  /// Sends `message`, which is not a `ping`, after every message kept before
  /// it. A message the connection can't take is kept if it is an `edited`, a
  /// `flipped`, a `field-focus`, a `rows-wanted` or a `resized` (replacing the
  /// one kept for the same field, switch, list or window), an `area-set` or
  /// `area-refused` (replacing the one kept for the same area), a desktop
  /// message (a `found-app` or `app-state` replacing the one for the same app,
  /// a `focused-app` dropping the focused set kept before it, one `dismiss`),
  /// or a `quit`, `reopen`, `settings`, `picked` or `open` (as `KeptMessages`
  /// keeps them), and dropped otherwise.
  void Send(const protocol::app::FromWorker &message);

  /// Whether the outbox can keep `events` more grid events: at most 4,096 are
  /// kept for an app that can't take them (R34). A selection move or a pending
  /// text replaces the one just before it for the same grid, and counts once.
  [[nodiscard]] bool GridRoom(std::size_t events) const;

  /// How many more grid events `GridRoom` takes.
  [[nodiscard]] std::size_t GridRoomLeft() const;

  /// Sends the edit of text area `node` of `window` that took `serial`, as an
  /// `area-edited`, after every message kept before it; an edit the
  /// connection can't take is kept (R9).
  void SendAreaEdit(std::uint32_t window, std::uint32_t node,
                    std::uint32_t serial, const AreaChange &change);

  /// Sends a `ping` after the messages sent or kept so far. The serial when
  /// the connection took it at once; a ping it couldn't take is kept, to be
  /// sent first when the connection can. Only one is ever kept.
  [[nodiscard]] std::optional<std::uint32_t> SendPing(std::uint32_t serial);

  /// Whether the outbox holds anything for the connection to take, so the loop
  /// waits for it to be writable. Not while it waits for a retry to seal an
  /// `area-edited`'s text, which no room helps.
  [[nodiscard]] bool WantsWritable() const {
    return ping_.has_value() || (!queue_.empty() && !retry_at_.has_value());
  }

  /// The connection can take messages: the kept ping first, then the queue in
  /// the order it was kept, until the connection can't take one or a seal
  /// fails. The serial of the kept ping if it was taken now.
  [[nodiscard]] std::optional<std::uint32_t> OnWritable();

  /// When a failed seal is next tried, in the microseconds of
  /// `WorkerOutput::Now()`: 100 ms after the first failure, doubling to 1 s.
  [[nodiscard]] std::optional<std::int64_t> RetryDue() const {
    return retry_at_;
  }

  /// The loop's wait ended: the queue is sent again if a retry is due.
  void OnTime();

  /// Whether `Send` was given any message since the last call, however it
  /// ended: sent, kept or dropped.
  [[nodiscard]] bool TakeGave();

  /// The window is destroyed: the `area-caret`s kept for its text areas, and
  /// the places they held in the queue, go.
  void DropCarets(std::uint32_t window);

  /// A commit removed text area `node` of `window`: its kept `area-caret`, and
  /// its place in the queue, go.
  void DropCaret(std::uint32_t window, std::uint32_t node);

  /// The app is gone: nothing is kept for it, and nothing more is sent.
  void Close();

 private:
  using AreaKey = std::pair<std::uint32_t, std::uint32_t>;

  /// One place of the queue: a message kept as it is, the next of the
  /// `KeptMessages`, or the next group of an area's edits.
  struct Entry {
    enum class Kind : std::uint8_t { kMessage, kKept, kEdits };
    Kind kind = Kind::kMessage;
    std::optional<protocol::app::FromWorker> message;
    AreaKey area;
  };

  /// How sending an edit ended.
  enum class Sent : std::uint8_t { kTaken, kRefused, kSealFailed };

  /// Whether `message` replaces `kept`: the same kind for the same field,
  /// list or window.
  [[nodiscard]] static bool Same(const protocol::app::FromWorker &kept,
                                 const protocol::app::FromWorker &message);
  /// Whether the event replaces the last kept message, a move or a pending
  /// text of the same grid.
  [[nodiscard]] bool CoalescesInto(const protocol::app::GridEvent &event) const;
  [[nodiscard]] std::size_t KeptGridEvents() const;
  [[nodiscard]] static bool Keeps(const protocol::app::FromWorker &message);
  [[nodiscard]] static bool IsTextStep(const Entry &entry);
  void KeepTextStep(const protocol::app::TextStep &step);
  void Keep(const protocol::app::FromWorker &message);
  /// Keeps `kept` among the `KeptMessages`; whether the queue needs a place
  /// for it (a caret is always kept, and frees the places of those it drops).
  [[nodiscard]] bool KeepKept(const scene::KeptMessage &kept);
  /// Frees the queue's places of the messages `KeptMessages` dropped, which
  /// it names by their number among those kept before the drop.
  void FreePlaces(const std::vector<std::size_t> &places);
  /// Ends every area's group of edits: what is kept next goes after them.
  void Barrier();
  /// Joins the groups of an area's edits that no message is between any
  /// more, as the one that was is replaced.
  void JoinEdits();
  [[nodiscard]] Sent SendEdit(const AreaKey &area, std::uint32_t serial,
                              const AreaChange &change);
  void KeepEdit(const AreaKey &area, std::uint32_t serial,
                const AreaChange &change);
  /// Sends the queue front to back; whether all of it went.
  [[nodiscard]] bool Flush();
  /// Sends an area's oldest group; whether all of it went.
  [[nodiscard]] bool FlushEdits(const AreaKey &area);
  void SealFailed();
  /// A queue entry's message, sent; whether the connection took it.
  [[nodiscard]] bool SendEntry(const Entry &entry);

  WorkerOutput *output_;
  std::deque<Entry> queue_;
  scene::KeptMessages messages_;
  std::map<AreaKey, AreaEdits> areas_;
  std::optional<std::uint32_t> ping_;
  std::optional<std::int64_t> retry_at_;
  std::int64_t retry_delay_ = 0;
  bool gave_ = false;
  bool closed_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_
