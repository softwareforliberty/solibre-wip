// The app lifecycle (desktop R13 to R21, R29, R33, R34): activating and
// starting found apps and the desktop, their starts' replies and ends, quit
// and force quit, the desktop's requests and feed, the shortcuts taken and the
// focused app. `AppSessions` owns `AppModel`, `DesktopFeed`, `Shortcuts`, the
// desktop's restarts, the apps record's text and timing and the messages kept
// for an app's worker that has no channel, and reaches the rest through two
// narrow ports: `WindowView`, which only reads, and `SessionOutput`, whose
// actions never call back into it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APP_SESSIONS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APP_SESSIONS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "app_model.h"
#include "desktop_feed.h"
#include "desktop_restarts.h"
#include "focus_rules.h"
#include "found_apps.h"
#include "input_events.h"
#include "scene/kept_messages.h"
#include "scene/menus.h"
#include "shortcuts.h"
#include "window_record.h"
#include "windows.h"

namespace solibre::display {

/// What the view says of a found app's connection and worker.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the sessions read.
struct AppConnectionFacts {
  /// Whether the app's connection is held (a stopped app's leftover is not
  /// its).
  bool connected = false;
  /// Whether the worker says the app is not responding.
  bool not_responding = false;
};

/// Everything `AppSessions` reads of the windows, the connections and the
/// workers, as one value.
struct WindowSnapshot {
  /// The stack, the lowest window first.
  std::vector<StackEntry> stack;
  /// The window with keyboard focus.
  std::optional<WindowKey> focused;
  /// Whether a `menu` window is shown, and the window that had keyboard focus
  /// before it (R26).
  bool menu_shown = false;
  std::optional<WindowKey> menu_return;
  /// Each found app's connection, in dock order.
  std::vector<AppConnectionFacts> apps;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What `AppSessions` reads: the model implements it over `WindowStack`,
/// `AppTable` and `WorkerTable`, and the tests fake it. It changes nothing.
class WindowView {
 public:
  WindowView() = default;
  WindowView(const WindowView &) = delete;
  WindowView &operator=(const WindowView &) = delete;
  WindowView(WindowView &&) = delete;
  WindowView &operator=(WindowView &&) = delete;
  virtual ~WindowView() = default;

  [[nodiscard]] virtual WindowSnapshot Snapshot() const = 0;
  /// Whether the app connections held are at R13's limit.
  [[nodiscard]] virtual bool AtAppLimit() const = 0;
  /// Whether the desktop's connection is held.
  [[nodiscard]] virtual bool DesktopHeld() const = 0;
  /// Whether the desktop's worker can be sent a message now.
  [[nodiscard]] virtual bool DesktopReady() const = 0;
};

/// What `AppSessions` asks the core to do. None of these calls back into
/// `AppSessions`: the model calls `OnFocused` once at the end of the event.
class SessionOutput {
 public:
  SessionOutput() = default;
  SessionOutput(const SessionOutput &) = delete;
  SessionOutput &operator=(const SessionOutput &) = delete;
  SessionOutput(SessionOutput &&) = delete;
  SessionOutput &operator=(SessionOutput &&) = delete;
  virtual ~SessionOutput() = default;

  /// Makes the found app's connection and worker, and asks the helper to
  /// start its bundle; the reply comes to `OnBundleReply`.
  virtual void StartBundle(std::size_t app, const FoundApp &found) = 0;
  /// The same for the desktop and its worker; the reply comes to
  /// `OnDesktopReply`.
  virtual void StartDesktop() = 0;
  /// Asks the helper to send `signal` to the process `pid`.
  virtual void Signal(std::int32_t pid, std::int32_t signal) = 0;
  /// Sends the found app's worker, or the desktop's, a message; whether the
  /// connection took it (false while there is no channel).
  [[nodiscard]] virtual bool SendToApp(std::size_t app,
                                       const scene::KeptMessage &message) = 0;
  [[nodiscard]] virtual bool SendToDesktop(const DesktopMessage &message) = 0;
  /// Asks the found app's worker to send its menus (`send-menus`); whether
  /// the connection took it.
  [[nodiscard]] virtual bool SendMenus(std::size_t app) = 0;
  /// Raises every window of the keys above the other normal windows, in
  /// order, and focuses the topmost.
  virtual void RaiseAndFocus(const std::vector<WindowKey> &keys) = 0;
  /// Gives keyboard focus to the window, or to none.
  virtual void FocusWindow(const std::optional<WindowKey> &key) = 0;
  /// Sends `close` to the window, as its close button does (R18).
  virtual void CloseWindow(const WindowKey &key) = 0;
  /// A found app's start failed: its connection and worker end.
  virtual void EndFoundApp(std::size_t app) = 0;
  /// R19: the found app's windows go at once and its worker ends.
  virtual void ForceEnd(std::size_t app) = 0;
  /// The found app's process ended (R14, R20): its connection is a stopped
  /// app's while windows remain, which the last one's closing ends with its
  /// worker, else it ends now.
  virtual void AppStopped(std::size_t app) = 0;
  /// R33: the desktop's windows go at once and its worker ends.
  virtual void EndDesktopConnection() = 0;
  /// A line for the log, `display-core: ...`.
  virtual void Print(const std::string &line) = 0;
  /// Replaces `core/apps` with the text; whether it was written.
  [[nodiscard]] virtual bool WriteAppsRecord(const std::string &text) = 0;
  /// The words of an errno, for a start's failure.
  [[nodiscard]] virtual std::string Reason(int error) const = 0;
};

class AppSessions {
 public:
  using Millis = std::int64_t;
  /// A start's reply: the process, or the errno.
  using Reply = std::expected<std::int32_t, int>;
  /// A call that names an app gives R34's problem for one past the found
  /// apps.
  using Problem = std::optional<std::string>;

  /// How long after the desktop's connection refused a message it is sent
  /// again.
  static constexpr Millis kRetry = 16;

  AppSessions(const WindowView &view, SessionOutput &output);

  /// The apps the core found, before the startup file is read.
  void SetApps(FoundApps apps);

  /// R32, R33: starts the desktop, unless it runs, starts, is held or keeps
  /// failing.
  void StartDesktop(Millis now);
  /// R17: activating an app.
  [[nodiscard]] Problem Activate(std::size_t app, Millis now);
  /// text-editor R14: opens the path in the first app that opens text: sent
  /// to it while it runs, else kept for it, starting it unfocused when it is
  /// stopped. With no such app the core prints a line.
  void OpenDocument(const std::string &path, Millis now);
  /// Whether an `open` waits for the app's start, which its `start` says.
  [[nodiscard]] bool Opening(std::size_t app) const;
  /// R19: quitting.
  [[nodiscard]] Problem Quit(std::size_t app);
  /// R25: the app's Settings.
  [[nodiscard]] Problem OpenSettings(std::size_t app);
  /// Toolkit-parts R32: the app's About, sent to an app that runs.
  [[nodiscard]] Problem OpenAbout(std::size_t app);
  /// R27: an item of the focused app's menus.
  [[nodiscard]] Problem Pick(std::size_t app, std::uint32_t item);

  /// R10, R13: found app `app`'s start was answered.
  void OnBundleReply(std::size_t app, const Reply &reply, Millis now);
  /// R11, R33: the desktop's start was answered.
  void OnDesktopReply(const Reply &reply, Millis now);
  /// A process ended: the app or the desktop it was, if either.
  void OnEnded(std::int32_t pid, Millis now);
  /// R33: the desktop's connection ended: its windows and worker go, its
  /// process is killed if it runs, and a new desktop is sent everything.
  void OnDesktopConnectionEnded();

  /// The found app showed a window.
  void OnWindowShown(std::size_t app);
  /// R22, file-tracking R42: the found app's menu set passes the core, which
  /// keeps only its enabled items' shortcuts and whether the app handles
  /// Settings. A set begins, its batches (an item's submenu items too) come,
  /// and the end gives the Settings flag: whether it changed, which asks the
  /// app's worker for its menus again, since the desktop has been told the
  /// old flag.
  void OnMenusBegin(std::size_t app);
  void OnMenuItems(std::size_t app,
                   const std::vector<scene::MenuItemSpec> &items);
  [[nodiscard]] bool OnMenusEnd(std::size_t app, bool settings);
  /// Whether the found app handles Settings, as its last set said.
  [[nodiscard]] bool Settings(std::size_t app) const {
    return model_.Settings(app);
  }
  /// The desktop's worker refused a message of the focused app's set, or
  /// needs the set again: asks the app's worker to send its menus once the
  /// desktop takes messages. Nothing for an app that isn't focused.
  void AskAgain(std::size_t app);
  /// R15: the window with keyboard focus is `window`, or none; the focused
  /// app follows it.
  void OnFocused(const std::optional<WindowKey> &window);

  /// The modifiers held, as the keys given to `OnKey` left them
  /// (`Shortcuts::HeldModifiers`).
  [[nodiscard]] std::uint8_t HeldModifiers() const {
    return shortcuts_.HeldModifiers();
  }
  /// R29: whether the key is taken, which goes no further; a taken press
  /// acts.
  [[nodiscard]] bool OnKey(const InputEvent &event, Millis now);

  /// R21, R34: sends the desktop what it has not been told, and the apps
  /// what was kept for them, and writes the record when due.
  void Pump(Millis now);
  /// Runs what is due: the desktop's restart, the retries and the record.
  void OnTime(Millis now);
  /// The earliest time something here is due.
  [[nodiscard]] std::optional<Millis> NextDeadline() const;

  /// The found apps and their runs, and the pids of the processes that run:
  /// the apps' in dock order, and the desktop's, 0 while it doesn't (R21).
  [[nodiscard]] const AppModel &Apps() const { return model_; }
  [[nodiscard]] std::vector<std::int32_t> Pids() const { return model_.Pids(); }
  [[nodiscard]] std::int32_t DesktopPid() const {
    return desktop_ == DesktopRun::kRunning ? desktop_pid_ : 0;
  }

  /// The focused app, which changes nothing and calls no action.
  [[nodiscard]] std::optional<std::size_t> FocusedApp() const {
    return model_.Focused();
  }

 private:
  /// Where the desktop's process is.
  enum class DesktopRun : std::uint8_t { kStopped, kPending, kRunning };

  [[nodiscard]] Problem Past(std::size_t app) const;
  [[nodiscard]] AppsView ViewOf(const WindowSnapshot &snapshot) const;
  void Send(std::size_t app, scene::MessageKind kind, std::uint32_t item = 0);
  void KeepAgain(std::size_t app, const scene::KeptMessage &message);
  [[nodiscard]] bool FlushKept(std::size_t app);
  void ForceQuit(std::size_t app);
  void OnAppEnded(std::size_t app);
  void OnDesktopEnded(Millis now);
  void RunShortcut(const ShortcutAction &action,
                   const WindowSnapshot &snapshot);
  void Apply(const FocusAnswer &answer);
  /// Whether the desktop took everything it was proposed.
  [[nodiscard]] bool FeedDesktop(const AppsView &view, Millis now);
  /// Sets the focused app, asking its worker for its menus when it changed
  /// to an app.
  void SetFocused(std::optional<std::size_t> app);
  void AskMenus(Millis now);
  void NoteRecord(const std::string &text, Millis now);

  const WindowView *view_;
  SessionOutput *output_;
  AppModel model_{FoundApps{}};
  DesktopFeed feed_;
  Shortcuts shortcuts_;
  DesktopRestarts restarts_;
  DesktopRun desktop_ = DesktopRun::kStopped;
  std::int32_t desktop_pid_ = 0;
  /// What waits for each app's worker, in dock order.
  std::vector<scene::KeptMessages> kept_;
  WindowRecord record_;
  /// The record's text as last noted, none before the first.
  std::optional<std::string> text_;
  std::optional<Millis> record_due_;
  std::optional<Millis> retry_;
  /// The focused app whose worker is to be asked for its menus, once the
  /// desktop's worker has been fed.
  std::optional<std::size_t> ask_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APP_SESSIONS_H_
