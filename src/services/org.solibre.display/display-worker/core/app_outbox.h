// What the worker sends its app, in order, when the app's connection may be
// full (R34, R42, R47, R48; scene-workers R6; text-editor R9, R15, R24): the
// messages the connection takes go at once, and while it can't take them one
// queue holds, in the order they were kept, the newest `field-focus` of each
// field, `rows-wanted` of each list and `resized` of each window, the newest
// `variant`, an app's
// `quit`, `reopen`, `settings`, `picked` and `open` by
// `scene/kept_messages.h`, the newest `area-set` and the newest `area-refused`
// of each text area, the newest `text-viewport` of each node, every `key`,
// `text-pointer`, `text-focus`, `grid-pointer` and `box-pointer` in order (at
// most 1,024, a drag replacing the drag kept last of its node; the release or
// `cancel` of a box press past them, and nothing of a press that was
// dropped), up to 1,024 `box-pointer` drags of boxes that keep `every` drag,
// counted apart, a further one replacing the newest of its press, the newest
// `cells-set` or
// `cells-refused` of each grid, and for the desktop the newest `found-app` and
// `app-state` of each app, the newest focused set and one `dismiss`; each
// `region` of a flip control's click, one of the 1,024
// (controls-state-in-app-part-1 R8); all others are dropped. One due `ping` is
// kept apart and goes first. A settle ping (steadier-speed-checks R19) goes
// after everything sent or kept before it, and is kept in the queue in order,
// up to 16, a 17th being dropped. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <set>
#include <vector>

#include "protocol/app.h"
#include "scene/kept_messages.h"
#include "worker_output.h"

namespace solibre::display {

/// A copy of the message, or none for one that holds a descriptor of its own,
/// which is sent in its `Out` form and never kept.
[[nodiscard]] std::optional<protocol::app::FromWorker> CopyOf(
    const protocol::app::FromWorker &message);

class AppOutbox {
 public:
  /// What becomes of a `region` the connection can't take: a flip control's
  /// click is kept, as the app holds the control's state
  /// (controls-state-in-app-part-1 R8).
  enum class RegionKeeping : std::uint8_t { kDropped, kKept };

  /// An outbox over `output`, which outlives it.
  explicit AppOutbox(WorkerOutput &output) : output_(&output) {}

  /// Sends `message`, which is not a `ping`, after every message kept before
  /// it. A message the connection can't take is kept if it is a
  /// `field-focus`, a `rows-wanted` or a `resized` (replacing the one kept
  /// for the same field, list or window), an `area-set` or
  /// `area-refused` (each replacing the same kind kept for the same area), a
  /// `text-viewport` (replacing the one of its node), a `key`, `text-pointer`,
  /// `text-focus`, `grid-pointer` or `box-pointer` (in order, up to 1,024, a
  /// box press's release or `cancel` past them; a `box-pointer` drag given
  /// with `every` in a 1,024 of its own), a `region` given with `kKept` (one
  /// of those 1,024, never merged), a desktop
  /// message (a `found-app` or `app-state` replacing the one for the same app,
  /// a `focused-app` dropping the focused set kept before it, one `dismiss`),
  /// or a `quit`, `reopen`, `settings`, `picked` or `open` (as `KeptMessages`
  /// keeps them), and dropped otherwise.
  void Send(const protocol::app::FromWorker &message,
            protocol::app::KeepDrags drags = protocol::app::KeepDrags::kNewest,
            RegionKeeping regions = RegionKeeping::kDropped);

  /// Drops what is kept of the boxes and flip controls of `window`, which has
  /// closed.
  void DropWindow(std::uint32_t window);

  /// Sends a `ping` after the messages sent or kept so far. The serial when
  /// the connection took it at once; a ping it couldn't take is kept, to be
  /// sent first when the connection can. Only one is ever kept.
  [[nodiscard]] std::optional<std::uint32_t> SendPing(std::uint32_t serial);

  /// What became of a settle ping.
  enum class SettleSend : std::uint8_t { kSent, kKept, kDropped };

  /// Sends a settle ping after the messages sent or kept so far, in order
  /// with them: `kSent` when the connection took it at once, `kKept` when it
  /// is kept in the queue to go when it can (at most 16 are kept), and
  /// `kDropped` for a 17th. It does not count as a message given (`TakeGave`).
  [[nodiscard]] SettleSend SendSettlePing(std::uint32_t serial);

  /// Whether the outbox holds anything for the connection to take, so the loop
  /// waits for it to be writable.
  [[nodiscard]] bool WantsWritable() const {
    return ping_.has_value() || !queue_.empty() || menus_lost_;
  }

  /// The connection can take messages: the kept ping first, then the queue in
  /// the order it was kept, until the connection can't take one. The serial
  /// of every ping taken now, in the order it was sent.
  [[nodiscard]] std::vector<std::uint32_t> OnWritable();

  /// Whether a focused set was dropped and nothing else is kept, so the core
  /// is to be asked for the set again.
  [[nodiscard]] bool WantsMenus() const {
    return menus_lost_ && queue_.empty();
  }

  /// The core was asked for the dropped set again.
  void AskedMenus() { menus_lost_ = false; }

  /// Whether `Send` was given any message since the last call, however it
  /// ended: sent, kept or dropped.
  [[nodiscard]] bool TakeGave();

  /// The app is gone: nothing is kept for it, and nothing more is sent.
  void Close();

 private:
  /// One place of the queue: a message kept as it is, or the next of the
  /// `KeptMessages`.
  struct Entry {
    /// `kEveryDrag` is a message too: a drag counted apart.
    enum class Kind : std::uint8_t { kMessage, kKept, kSettlePing, kEveryDrag };
    Kind kind = Kind::kMessage;
    std::optional<protocol::app::FromWorker> message;
    /// The serial of a settle ping.
    std::uint32_t serial = 0;
  };

  /// Whether `message` replaces `kept`: the same kind for the same field,
  /// list or window.
  [[nodiscard]] static bool Same(const protocol::app::FromWorker &kept,
                                 const protocol::app::FromWorker &message);
  /// Whether `message` is kept when it can't be sent, a `region` only as
  /// `regions` says.
  [[nodiscard]] static bool Keeps(const protocol::app::FromWorker &message,
                                  RegionKeeping regions);
  void Keep(const protocol::app::FromWorker &message,
            protocol::app::KeepDrags drags);
  /// Keeps `message`, a drag of a box of `window` that keeps `every` one; with
  /// 1,024 kept, it replaces the newest of its press, or is dropped.
  void KeepEveryDrag(const protocol::app::FromWorker &message,
                     std::uint32_t window);
  /// Keeps a message of a focused set, which `focused-app` starts anew; past
  /// 1,024 kept messages the set is dropped whole, and so is the rest of it.
  void KeepFocused(const protocol::app::FromWorker &message);
  /// Applies the focused set's rules to `message`, which `Send` was given,
  /// whether it is sent or kept: a `focused-app` ends the drop and the set
  /// kept; whether `message` is to go on, which is not so for the rest of a
  /// dropped set.
  [[nodiscard]] bool AdmitFocused(const protocol::app::FromWorker &message);
  void DropFocusedSet();
  /// Keeps input to a field, area, grid or box after those kept, up to 1,024
  /// of it, and the end of a box press past them.
  void KeepInput(const protocol::app::FromWorker &message);
  /// Puts `message` in the place of the last kept, if it is a drag that
  /// replaces it; whether it did.
  [[nodiscard]] bool ReplaceLastDrag(const protocol::app::FromWorker &message);
  /// Whether `message` is to go on, which the rules of a focused set and of a
  /// dropped box press decide.
  [[nodiscard]] bool Admit(const protocol::app::FromWorker &message);
  /// Whether `pointer` is to go on, which is not so for the drags and the end
  /// of a press that was dropped.
  [[nodiscard]] bool AdmitBoxPointer(const protocol::app::BoxPointer &pointer);
  /// Sends the queue front to back, adding the serial of each settle ping
  /// taken to `pings`; whether all of it went.
  [[nodiscard]] bool Flush(std::vector<std::uint32_t> &pings);
  /// A queue entry's message, sent; whether the connection took it.
  [[nodiscard]] bool SendEntry(const Entry &entry);

  WorkerOutput *output_;
  std::deque<Entry> queue_;
  scene::KeptMessages messages_;
  std::optional<std::uint32_t> ping_;
  /// How many messages of the focused set are in `queue_`.
  std::size_t focused_kept_ = 0;
  /// The focused set passed its bound and was dropped: the rest of its
  /// messages are dropped, until the next `focused-app`.
  bool focused_dropped_ = false;
  /// The core is to be asked for the dropped set again, once `queue_` is
  /// empty.
  bool menus_lost_ = false;
  bool gave_ = false;
  bool closed_ = false;
  /// The windows whose box press now under way was dropped.
  std::set<std::uint32_t> lost_presses_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_OUTBOX_H_
