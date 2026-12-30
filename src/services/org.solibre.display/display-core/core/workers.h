// What the core keeps of each live worker: the windows it has sent, its
// buffers and which lease each holds, and the sync it waits on (R35, R37,
// R44, R45). It checks every worker message by [Limits](spec.md#limits) and
// R24's `window` and `window-gone` rules. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WORKERS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WORKERS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "pixels.h"
#include "protocol/worker.h"
#include "scene/item_list.h"
#include "scene/menus.h"
#include "windows.h"

namespace solibre::display {

/// The wire's menu items as the scene's, for a check or a shortcut.
[[nodiscard]] std::vector<scene::MenuItemSpec> ItemsOf(
    const std::vector<protocol::worker::MenuItem> &items);

/// The sync of [Definitions](spec.md#definitions) for one worker: the core
/// sends `sync` after any message but `sync` and `release` while none is
/// outstanding, and the next at once when the answer arrives and such a message
/// was sent since. A channel's opening messages, `hello` to the last `font`,
/// count as one send.
class SyncClock {
 public:
  using Millis = std::int64_t;

  /// How long a worker has to answer a sync.
  static constexpr Millis kDeadline = 1000;

  /// A message other than `sync` and `release` was sent at `now`: the serial
  /// of the `sync` to send now, or nothing when one is outstanding.
  [[nodiscard]] std::optional<std::uint32_t> AfterSend(Millis now);

  /// The worker answered: the serial of the next `sync` to send now, when a
  /// message was sent since the answered one. Nothing for a serial that isn't
  /// the outstanding one.
  [[nodiscard]] std::optional<std::uint32_t> Synced(std::uint32_t serial,
                                                    Millis now);

  [[nodiscard]] std::optional<std::uint32_t> Outstanding() const {
    return outstanding_;
  }

  /// When the outstanding sync is due; nothing while none is.
  [[nodiscard]] std::optional<Millis> Deadline() const;

 private:
  [[nodiscard]] std::uint32_t Send(Millis now);

  std::uint32_t last_ = 0;
  std::optional<std::uint32_t> outstanding_;
  Millis sent_at_ = 0;
  bool sent_since_ = false;
};

/// A window's content size, in logical units.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that is compared and sent.
struct WindowSize {
  int width = 0;
  int height = 0;
  auto operator<=>(const WindowSize &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The `resize` of one window of a worker (R47): at most one is outstanding,
/// the size wanted is sent once it is answered, and one the connection could
/// not take is due again 16 ms after the refusal. It keeps the size last
/// sent, which the size wanted is compared with; the size wanted is the
/// window stack's.
class ResizeState {
 public:
  using Millis = SyncClock::Millis;

  /// How long after a refused `resize` the newest size is tried again.
  static constexpr Millis kRetryAfter = 16;

  /// A window the worker made at `shown`, which is the size last sent.
  explicit ResizeState(const WindowSize &shown) : sent_(shown) {}

  /// The size to send a `resize` for at `now` when `wanted` is the window's
  /// size: nothing while one is outstanding, nothing when `wanted` is the
  /// size last sent (which also clears what was due), nothing before a
  /// refusal's retry time.
  [[nodiscard]] std::optional<WindowSize> Next(const WindowSize &wanted,
                                               Millis now);

  /// The connection took a `resize` of the size: it is outstanding.
  void Taken(const WindowSize &size);

  /// The connection could not take a `resize` at `now`: the newest size is
  /// due 16 ms later, and no try before.
  void Refused(Millis now);

  /// A `resized` of the size: whether it answers the outstanding `resize`,
  /// which it then ends.
  bool Answered(const WindowSize &size);

  [[nodiscard]] const std::optional<WindowSize> &Outstanding() const {
    return outstanding_;
  }
  /// When a refused `resize` is due again; nothing when none is.
  [[nodiscard]] const std::optional<Millis> &Due() const { return due_; }

 private:
  WindowSize sent_;
  std::optional<WindowSize> outstanding_;
  std::optional<Millis> due_;
};

/// Why the core has asked for a worker to be killed, if it has. `kCrashQuiet`
/// is a crash's kill already under way when R41 removed the worker's last
/// window: its end prints the crash's line and starts no worker.
enum class Kill { kNone, kQuiet, kCrash, kCrashQuiet };

class WorkerState {
 public:
  /// Windows one worker may hold, and the most device pixels a window and a
  /// buffer have along an edge.
  static constexpr std::size_t kMaxWindows = 256;
  static constexpr int kMaxDevicePixels = kMaxWindowDevicePixels;
  static constexpr std::size_t kMaxBuffersPerWindow = 2;
  /// The device pixels all of a worker's windows may have together.
  static constexpr std::int64_t kMaxTotalDevicePixels = kMaxAppDevicePixels;
  static constexpr std::uint32_t kStrideSlack = 256;

  /// A worker of the app, over a screen drawn at `scale`; `desktop` when the
  /// app's connection is the desktop's, the only one that may make desktop
  /// windows (desktop R34); `theme_right` when the connection holds the
  /// theme right, the only one whose `set-variant` is taken
  /// (system-settings R7).
  WorkerState(WorkerId id, AppId app, double scale, bool desktop = false,
              bool theme_right = false)
      : id_(id),
        app_(app),
        scale_(scale),
        desktop_(desktop),
        theme_right_(theme_right) {}

  [[nodiscard]] WorkerId Id() const { return id_; }
  [[nodiscard]] AppId App() const { return app_; }
  [[nodiscard]] bool Desktop() const { return desktop_; }
  [[nodiscard]] bool ThemeRight() const { return theme_right_; }
  [[nodiscard]] SyncClock &Clock() { return clock_; }
  [[nodiscard]] const SyncClock &Clock() const { return clock_; }

  /// What is wrong with the message, by Limits and R24, or nothing. A message
  /// `Ignores` isn't checked.
  [[nodiscard]] std::optional<std::string> Check(
      const protocol::worker::FromWorker &message) const;

  /// Whether the message is a `buffer`, `frame` or `cursor` for a window the
  /// core removed (R41), which the core drops with its descriptors.
  [[nodiscard]] bool Ignores(const protocol::worker::FromWorker &message) const;

  /// A menu set the worker sends is counted here as it passes, never held
  /// (file-tracking R42): `menus-begin` drops any part counted, a checked
  /// `menu` begins its lists, and `OnMenusEnd` closes the set at a checked
  /// `menus-end` (desktop R22). A set is the worker's, so it ends with the
  /// worker.
  void OnMenusBegin();
  void OnMenu(const protocol::worker::Menu &menu);
  /// A `menu` is the begin of its lists: its own list's batches, its end,
  /// then the same for each submenu item in turn. The problem when a batch or
  /// an end isn't the next of them, doesn't add up to the count, or breaks a
  /// Limits rule of its own items.
  [[nodiscard]] std::optional<std::string> OnMenuItems(
      const protocol::worker::MenuItems &batch);
  [[nodiscard]] std::optional<std::string> OnMenuItemsEnd(
      const protocol::worker::MenuItemsEnd &end);
  void OnMenusEnd();

  /// Whether the core is passing the set being counted on to the desktop's
  /// worker: it does for the focused app's, until the focus moves or the
  /// desktop's worker refuses a message.
  [[nodiscard]] bool Passing() const { return passing_; }
  void SetPassing(bool passing) { passing_ = passing; }

  /// The worker sent a checked `window`.
  void OnWindow(const protocol::worker::Window &window);
  /// Whether the worker has ever held a window, which R20's `gone` is judged
  /// by.
  [[nodiscard]] bool HeldWindow() const { return held_window_; }

  /// The size to send the window a `resize` for when `wanted` is its size
  /// at `now` (R47), and what was sent: taken by the connection or refused.
  [[nodiscard]] std::optional<WindowSize> NextResize(std::uint32_t window,
                                                     const WindowSize &wanted,
                                                     ResizeState::Millis now);
  void ResizeSent(std::uint32_t window, const WindowSize &size, bool taken,
                  ResizeState::Millis now);
  /// The windows whose refused `resize` is due again at `now`, and the
  /// earliest time one is; nothing when none is. A window the core removed
  /// has none.
  [[nodiscard]] std::vector<std::uint32_t> ResizesDue(
      ResizeState::Millis now) const;
  [[nodiscard]] std::optional<ResizeState::Millis> ResizeDeadline() const;
  /// The worker sent a checked `resized`: the window has its size, and the
  /// buffers of its old size the core no longer holds are dropped.
  void OnResized(const protocol::worker::Resized &resized);

  /// The worker sent a checked `window-gone`: its id is free again and its
  /// buffers are closed.
  void OnWindowGone(std::uint32_t window);

  /// The core removed the window (R41): its buffers are closed, and its id is
  /// kept until the worker's `window-gone`. The ids of the buffers the worker
  /// still thinks the core holds, which the core releases (R37).
  [[nodiscard]] std::vector<std::uint32_t> RemoveWindow(std::uint32_t window);

  /// Whether the worker holds the window, and how many it holds.
  [[nodiscard]] bool HasWindow(std::uint32_t window) const;
  [[nodiscard]] std::size_t WindowCount() const { return windows_.size(); }

  /// Keeps a checked `buffer` and the lease the core mapped for it.
  void OnBuffer(const protocol::worker::Buffer &buffer,
                std::unique_ptr<PixelLease> lease);

  /// A checked `frame` names its buffer, which is now pending for its window.
  /// An earlier pending one is no longer wanted: its id is given, and it is
  /// released.
  [[nodiscard]] std::optional<std::uint32_t> OnFrame(
      const protocol::worker::Frame &frame);

  /// The window's pending buffer, its lease taken for the window to show.
  struct Shown {
    std::uint32_t buffer = 0;
    std::unique_ptr<PixelLease> lease;
  };
  [[nodiscard]] std::optional<Shown> TakePending(std::uint32_t window);
  [[nodiscard]] bool HasPending(std::uint32_t window) const {
    return pending_.contains(window);
  }

  /// A window's earlier shown lease comes back as its buffer is released: the
  /// buffer is free to be named in a `frame` again.
  void Returned(std::uint32_t buffer, std::unique_ptr<PixelLease> lease);

  /// The area in pixels of a buffer the worker made, 0 for any other.
  [[nodiscard]] std::int64_t BufferPixels(std::uint32_t buffer) const;
  /// How many buffers the worker holds, whichever window they belong to.
  [[nodiscard]] std::size_t BufferCount() const { return buffers_.size(); }

  /// The worker's process: its pid once the helper has replied (0 before),
  /// whether its `hello` has been agreed, whether its app has gone (R31),
  /// whether it has missed a sync deadline (R45) and the kill asked of it.
  [[nodiscard]] std::int32_t Pid() const { return pid_; }
  void SetPid(std::int32_t pid) { pid_ = pid; }
  [[nodiscard]] bool Agreed() const { return agreed_; }
  void MarkAgreed() { agreed_ = true; }
  [[nodiscard]] bool AppGone() const { return app_gone_; }
  void MarkAppGone() { app_gone_ = true; }
  [[nodiscard]] bool Unresponsive() const { return unresponsive_; }
  void SetUnresponsive(bool unresponsive) { unresponsive_ = unresponsive; }
  /// Whether the worker says its app is not responding (toolkit-demo R48): a
  /// flag of its own, set by `not-responding` and cleared only by
  /// `responding`, apart from the sync watchdog's `Unresponsive`.
  [[nodiscard]] bool NotResponding() const { return not_responding_; }
  void SetNotResponding(bool marked) { not_responding_ = marked; }
  [[nodiscard]] Kill Killing() const { return kill_; }
  void MarkKill(Kill kind) { kill_ = kind; }

  /// A `settle` was sent the worker (steadier-speed-checks R19).
  void SettleSent();
  /// The worker answered its oldest outstanding `settle`: the windows it
  /// had open when that settle was sent, by id. Meant only after `Check`
  /// found one outstanding.
  [[nodiscard]] std::vector<std::uint32_t> OnSettled();

 private:
  enum class State { kFree, kPending, kShown };
  struct Buffer {
    std::int64_t pixels = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t window = 0;
    State state = State::kFree;
    std::unique_ptr<PixelLease> lease;
  };
  struct Open {
    int width = 0;
    int height = 0;
    bool removed = false;
    protocol::worker::WindowKind kind = protocol::worker::WindowKind::kNormal;
    ResizeState resize{WindowSize{}};
    /// How many settles had been sent the worker when the window was made.
    std::uint64_t settles_sent_at_open = 0;
  };

  /// The menu whose lists are coming: its own list's count, how many submenu
  /// lists are still owed after its own (the core keeps no id: the lists'
  /// names are checked by the workers that take them), and the list being
  /// counted.
  struct Counting {
    std::uint32_t count = 0;
    std::uint32_t submenus_owed = 0;
    bool own_ended = false;
    std::optional<scene::ItemCount> list;
  };

  /// The menu being counted when `target` and `list` are those of its next
  /// list, else the problem.
  [[nodiscard]] std::expected<std::reference_wrapper<Counting>, std::string>
  ListFor(std::uint32_t target, std::uint32_t list);

  [[nodiscard]] std::optional<std::string> CheckWindow(
      const protocol::worker::Window &window) const;
  /// Desktop R34 and R35: a desktop window is the desktop's alone, one `bar`,
  /// one `dock` and two `menu`s at most.
  [[nodiscard]] std::optional<std::string> CheckKind(
      const protocol::worker::Window &window) const;
  [[nodiscard]] std::optional<std::string> CheckBuffer(
      const protocol::worker::Buffer &buffer) const;
  [[nodiscard]] std::optional<std::string> CheckResized(
      const protocol::worker::Resized &resized) const;
  [[nodiscard]] std::optional<std::string> CheckFrame(
      const protocol::worker::Frame &frame) const;
  /// Desktop R22: a `menu` is the next of the set, which stays within
  /// Limits, and a `menus-end` counts the set's menus.
  [[nodiscard]] std::optional<std::string> CheckMenu(
      const protocol::worker::Menu &menu) const;
  /// Desktop R34: a request of the desktop's comes from the desktop.
  [[nodiscard]] std::optional<std::string> CheckRequest() const;
  /// Desktop R39, text-editor R16: a `raise-window`'s window is a normal
  /// window of this connection.
  [[nodiscard]] std::optional<std::string> CheckRaise(
      const protocol::worker::RaiseWindow &raise) const;
  /// Text-editor R14: an `open-document` is an app's, of an absolute path.
  [[nodiscard]] std::optional<std::string> CheckOpenDocument(
      const protocol::worker::OpenDocument &open) const;
  /// System-settings R7: a `set-variant` is of a connection with the right.
  [[nodiscard]] std::optional<std::string> CheckSetVariant() const;
  [[nodiscard]] std::optional<std::string> CheckOther(
      const protocol::worker::FromWorker &message) const;
  [[nodiscard]] std::optional<std::string> CheckSyncOrMenu(
      const protocol::worker::FromWorker &message) const;
  /// The window is open, or the problem, which is its number between the
  /// words given.
  [[nodiscard]] std::optional<std::string> CheckOpen(
      std::uint32_t window, std::string_view before,
      std::string_view after) const;
  [[nodiscard]] std::optional<std::string> CheckMenusEnd(
      const protocol::worker::MenusEnd &end) const;
  void DropBuffers(std::uint32_t window);
  /// Whether the buffer is of the size its window has now, in device pixels.
  [[nodiscard]] bool IsCurrent(const Buffer &buffer, const Open &window) const;
  void DropIfOld(std::uint32_t buffer);
  [[nodiscard]] std::int64_t DevicePixelsOf(int width, int height) const;

  WorkerId id_;
  AppId app_;
  double scale_;
  bool desktop_;
  bool theme_right_;
  SyncClock clock_;
  std::map<std::uint32_t, Open> windows_;
  std::map<std::uint32_t, Buffer> buffers_;
  std::map<std::uint32_t, std::uint32_t> pending_;
  bool in_set_ = false;
  /// The menus whose lists all ended, which is the index of the next menu.
  std::uint32_t menus_seen_ = 0;
  std::optional<Counting> counting_;
  bool passing_ = false;
  std::int32_t pid_ = 0;
  bool agreed_ = false;
  bool app_gone_ = false;
  bool held_window_ = false;
  bool unresponsive_ = false;
  bool not_responding_ = false;
  Kill kill_ = Kill::kNone;
  /// The settles sent the worker, and how many of them it has answered.
  std::uint64_t settles_sent_ = 0;
  std::uint64_t settles_answered_ = 0;
};

/// The live workers, by id.
class WorkerTable {
 public:
  /// Adds a worker for the app and gives it the next id.
  WorkerState &Add(AppId app, double scale, bool desktop = false,
                   bool theme_right = false);
  [[nodiscard]] WorkerState *Find(WorkerId id);
  [[nodiscard]] const WorkerState *Find(WorkerId id) const;
  /// The worker whose process has this pid, if the table holds one.
  [[nodiscard]] WorkerState *FindByPid(std::int32_t pid);
  /// Every worker's state, by id. The table alone adds and removes workers.
  [[nodiscard]] auto All() { return std::views::values(workers_); }
  [[nodiscard]] auto All() const { return std::views::values(workers_); }
  void Remove(WorkerId id) { workers_.erase(id); }
  [[nodiscard]] std::size_t Size() const { return workers_.size(); }

 private:
  WorkerId next_ = 1;
  std::map<WorkerId, WorkerState> workers_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WORKERS_H_
