// What the core keeps of its apps, workers and windows, and what it does with
// each message, input event and time that reaches it (R17 to R19, R34 to R37,
// R41): the model the edges drive, over the ports it sends through. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DISPLAY_MODEL_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DISPLAY_MODEL_H_

// jscpd:ignore-start (each file names the standard headers it uses)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "app_model.h"
#include "app_sessions.h"
#include "apps.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "found_apps.h"
#include "frame_pump.h"
#include "input_events.h"
#include "key_repeat.h"
#include "pixels.h"
#include "process_queue.h"
#include "protocol/processes.h"
#include "protocol/worker.h"
#include "router.h"
#include "scene.h"
#include "session.h"
#include "startup.h"
#include "variant_store.h"
#include "window_record.h"
#include "windows.h"
#include "workers.h"

namespace solibre::display {

/// The messages the model sends a worker, which carry no descriptor: the
/// theme and the fonts go by `CoreOutput::SendTheme`.
using CoreMessage = std::variant<
    protocol::worker::Hello, protocol::worker::Start, protocol::worker::Screen,
    protocol::worker::Variant, protocol::worker::Pointer, protocol::worker::Key,
    protocol::worker::Scroll, protocol::worker::Focus, protocol::worker::Resize,
    protocol::worker::Close, protocol::worker::Sync, protocol::worker::Release,
    protocol::worker::Quit, protocol::worker::Reopen,
    protocol::worker::Settings, protocol::worker::Picked,
    protocol::worker::Open, protocol::worker::FoundApp,
    protocol::worker::AppState, protocol::worker::FocusedApp,
    protocol::worker::FocusedMenu, protocol::worker::FocusedMenuItems,
    protocol::worker::FocusedMenuItemsEnd, protocol::worker::FocusedMenusEnd,
    protocol::worker::Dismiss, protocol::worker::About,
    protocol::worker::SendMenus, protocol::worker::Settle>;

/// What the model does to the world: the edge implements it over the worker
/// channels, the helpers, the kernel log and the runtime folder, and the
/// tests fake it. Nothing here waits.
class CoreOutput {
 public:
  CoreOutput() = default;
  CoreOutput(const CoreOutput &) = delete;
  CoreOutput &operator=(const CoreOutput &) = delete;
  CoreOutput(CoreOutput &&) = delete;
  CoreOutput &operator=(CoreOutput &&) = delete;
  virtual ~CoreOutput() = default;

  /// Sends a message to a worker's channel; one that can't be sent is dropped
  /// by the edge (R6). Whether the connection took it: false when it was full
  /// (`EAGAIN`), as the `resize` retry of R47 reads it, and when the worker
  /// has no channel, which desktop R28 keeps messages for.
  virtual bool Send(WorkerId worker, const CoreMessage &message) = 0;
  /// Sends the `theme`, in the variant the card is in, and then each `font`
  /// of R28.
  virtual void SendTheme(WorkerId worker,
                         protocol::worker::ThemeVariant variant) = 0;
  /// Makes the worker's channel and asks the helper for `start-worker` with
  /// the app's connection, answering for it with the purpose of starting
  /// that worker; the reason, if either step fails (R18).
  virtual std::expected<void, int> StartWorker(AppId app, WorkerId worker) = 0;
  /// Asks the helper to signal a process.
  virtual void Request(ProcessPurpose purpose,
                       const protocol::processes::Signal &signal) = 0;
  /// Asks the helper to start the test client of the startup file's entry
  /// with this title, answering for it with the purpose of starting that
  /// app; the reason, if it can't be asked (R20).
  virtual std::expected<void, int> StartTestClient(
      std::size_t entry, const std::string &title) = 0;
  /// Makes the connection of found app `index` (desktop R7) and asks the
  /// helper to start its bundle's entry with it, or the desktop, whose
  /// connection is `app`; the reason, if either step fails (R13).
  virtual std::expected<void, int> StartBundle(AppId app, std::size_t index,
                                               const FoundApp &found) = 0;
  virtual std::expected<void, int> StartDesktop(AppId app) = 0;
  /// Replaces `core/apps` with the text; whether it was written (R21).
  virtual bool WriteAppsRecord(const std::string &text) = 0;
  /// Closes the core's copy of the app's connection (R41, R47).
  virtual void CloseApp(AppId app) = 0;
  /// Closes the worker's core channel, if it is still open (R19).
  virtual void CloseChannel(WorkerId worker) = 0;
  /// Removes the worker's reconnect socket (R47).
  virtual void RemoveReconnectSocket(std::int32_t pid) = 0;
  /// Writes a line to the kernel log.
  virtual void Print(const std::string &line) = 0;
  /// Replaces `core/windows` with the text; whether it was written (R43).
  virtual bool WriteRecord(const std::string &text) = 0;
  /// The words of an errno.
  [[nodiscard]] virtual std::string Reason(int error) const = 0;
};

/// What the edge tells the model of a worker's core channel: each message the
/// decoder accepted, a packet it refused, and the channel's end.
class WorkerEvents {
 public:
  WorkerEvents() = default;
  WorkerEvents(const WorkerEvents &) = delete;
  WorkerEvents &operator=(const WorkerEvents &) = delete;
  WorkerEvents(WorkerEvents &&) = delete;
  WorkerEvents &operator=(WorkerEvents &&) = delete;
  virtual ~WorkerEvents() = default;

  /// A worker sent a message.
  virtual void OnWorker(WorkerId id, protocol::worker::FromWorker message,
                        std::int64_t now) = 0;
  /// A packet from the worker's channel that its decoder refused, or one that
  /// R6 forbids: a protocol error (R4, R35).
  virtual void OnProtocolError(WorkerId id, const std::string &problem) = 0;
  /// A worker's core channel ended before the helper said it ended (R47).
  virtual void OnChannelClosed(WorkerId id) = 0;
  /// The edge has given the model every message it read from the worker's
  /// channel in one wakeup.
  virtual void OnBatchEnd(WorkerId id) = 0;
};

class DisplayModel final : public FrameSource,
                           public WorkerEvents,
                           private WindowView,
                           private SessionOutput {
 public:
  using Millis = std::int64_t;

  /// How long a worker has to close a window after `close` is sent, and how
  /// long one that missed its sync deadline has to answer before it is killed.
  static constexpr Millis kCloseWait = 3000;
  static constexpr Millis kKillWait = 3000;

  /// A model that starts in `variant`, the stored one as the core holds it at
  /// its start (system-settings R3), and keeps each switch a worker's
  /// `set-variant` makes in `store`, which outlives the model.
  DisplayModel(const ScreenGeometry &screen, Theme theme, TextShaper &shaper,
               PixelMapper &mapper, CoreOutput &output, FrameStats &stats,
               Variant variant, VariantStore &store);

  /// The startup file's nodes (from `file`, which names it in a line), to
  /// start in order (R20): the first at the next `OnTime`, and each next when
  /// the previous one's window is shown or 5 seconds after it was started.
  void SetStartup(std::vector<StartupEntry> entries, std::string file);
  /// The apps the core found (desktop R6), before the startup file is read.
  void SetApps(FoundApps apps);
  /// The desktop's service bundle's folder (desktop R31), which the desktop's
  /// `start` names, before the first `OnTime`.
  void SetDesktopBundle(std::string folder) {
    desktop_bundle_ = std::move(folder);
  }
  /// The stored variant changed from elsewhere (R3's late values, R6): the
  /// model switches to it as a `set-variant` does, and stores nothing.
  void OnStoredVariant(Variant variant);
  /// An app connected from the peer process `peer_pid`: its id, or nothing
  /// at the limit of 16, when the edge closes the connection unread (R17).
  [[nodiscard]] std::optional<AppId> OnAppConnection(std::int32_t peer_pid);
  /// The edge holds the connection: starts the app's worker (R18).
  void OnAppAdopted(AppId app, Millis now);
  /// The helper answered the request the purpose names.
  void OnProcessReply(const ProcessPurpose &purpose,
                      const protocol::processes::Reply &reply, Millis now);
  /// The pids of the workers, the apps and the desktop the model holds, which
  /// the core claims on each connection to the process helper (R19, desktop
  /// R11): the workers with a pid, and the test clients and found apps
  /// started and not yet ended, and the desktop while it runs.
  [[nodiscard]] protocol::processes::Claim HeldProcesses() const;
  /// The helper says a process ended. A worker `gone` exited with status 0
  /// when it has held a window and holds none, and crashed otherwise (R20).
  void OnEnded(const protocol::processes::Ended &reported, Millis now);
  void OnProtocolError(WorkerId id, const std::string &problem) override;
  void OnChannelClosed(WorkerId id) override;
  void OnBatchEnd(WorkerId id) override;
  void OnWorker(WorkerId id, protocol::worker::FromWorker message,
                Millis now) override;
  /// An input event: the pointer moves first, then the router sends the event
  /// to the card, to a window's worker, or to a move or a close (R38 to R40).
  void OnInput(const InputEvent &event, Millis now);
  /// The settle request (steadier-speed-checks R19): handles each of the
  /// input events waiting as `OnInput` does, then sends one `settle` to each
  /// worker that has a pid and a window, behind everything sent it so far. A
  /// `settle` the connection can't take is dropped and not counted as sent.
  void OnSettleRequest(std::span<const InputEvent> events, Millis now);
  /// Sends `close` to the window's worker, and removes the window if it is
  /// still there 3 seconds later (R41).
  void CloseWindow(const WindowKey &key, Millis now);
  void OnTime(Millis now) override;

  /// The found apps and the state of each.
  [[nodiscard]] const AppModel &Apps() const { return sessions_.Apps(); }

  [[nodiscard]] bool WantsFrame() const override;
  [[nodiscard]] Frame BuildFrame(std::size_t buffer) override;
  void FrameShown(std::size_t buffer) override;
  [[nodiscard]] std::optional<Millis> NextDeadline() const override;

  [[nodiscard]] const WindowStack &Windows() const { return stack_; }
  [[nodiscard]] std::optional<WindowKey> CloseHovered() const {
    return router_.CloseHovered();
  }
  /// What `AppSessions` reads of the windows, the connections and the
  /// workers, as one value; public for the tests, which read it too.
  // NOLINTNEXTLINE(misc-override-with-different-visibility)
  [[nodiscard]] WindowSnapshot Snapshot() const override;
  /// How many times the model has told `AppSessions` the focused window, and
  /// asked `NextFocus` for the answer to a window gone or a menu closed: once
  /// at the end of each event that needed it.
  struct FocusTally {
    std::size_t told = 0;
    std::size_t asked = 0;
  };
  [[nodiscard]] FocusTally FocusCalls() const { return tally_; }
  [[nodiscard]] std::size_t AppCount() const { return apps_.Size(); }
  [[nodiscard]] std::size_t WorkerCount() const { return workers_.Size(); }

 private:
  void StartWorkerFor(AppId app);
  /// The bundle folder the connection's start named, the worker's `start`
  /// tells (desktop R42); empty for an unidentified connection.
  [[nodiscard]] std::string BundleOf(AppId app) const;
  /// The About values the worker's `start` tells.
  [[nodiscard]] protocol::worker::AboutValues AboutOf(AppId app) const;
  /// Whether an `open` waits for the found app's start.
  [[nodiscard]] bool OpeningOf(AppId app) const;
  /// Whether the connection holds the theme right (system-settings R7).
  [[nodiscard]] bool ThemeRightOf(AppId app) const;
  void RunStartupEntry(const StartupQueue::Due &due);
  /// Tells `AppSessions` of each start that failed in its own action, when
  /// that action has returned, as its actions never call back into it.
  void AnswerFailedStarts(Millis now);
  void FailStart(AppId app, WorkerId id);
  void OnCrash(AppId app, const protocol::processes::Ended &ended);
  void RemoveAppWindows(AppId app);
  // The app's windows and record go; `EndApp` also closes its connection.
  void ForgetApp(AppId app);
  void EndApp(AppId app);
  // What a worker's end is, as R20 reads a `gone`.
  [[nodiscard]] protocol::processes::Ended AsReported(
      const protocol::processes::Ended &reported,
      const WorkerState &state) const;
  void Recreate(WorkerState &state, Window &window,
                const protocol::worker::Window &opened);
  void SyncAfterSend(WorkerState &state);
  /// Sends the worker the message; whether its connection took it.
  bool SendTo(WorkerId id, const CoreMessage &message);
  void KillWorker(WorkerId id, Kill kind);
  /// R41: kills a worker left with no window and closes its app connection.
  void EndWorker(WorkerId id);
  /// R41: after the core removed a window of the app, ends the app's current
  /// worker if the app has no window left.
  void EndIfEmpty(AppId app);
  /// R37: tells the worker the core no longer holds these buffers.
  void ReleaseHeld(WorkerId id, const std::vector<std::uint32_t> &buffers);
  void Dispatch(WorkerState &state, protocol::worker::FromWorker &message);
  void Handle(WorkerState &state, const protocol::worker::Window &opened);
  void ShowDesktopWindow(WorkerState &state, const WindowKey &key,
                         const protocol::worker::Window &opened,
                         const std::optional<WindowKey> &before);
  /// R12, R11: a normal or panel window of an app.
  void ShowAppWindow(WorkerState &state, const WindowKey &key,
                     const protocol::worker::Window &opened,
                     const std::optional<WindowKey> &before);
  [[nodiscard]] bool OwnerIsValid(const WorkerState &state,
                                  const WindowKey &key,
                                  const protocol::worker::Window &opened);
  [[nodiscard]] bool MenuOwnerIsValid(const WorkerState &state,
                                      const protocol::worker::Window &opened);
  /// R26: closes the menu that is open, an app's pop-up or the desktop's.
  void CloseMenus();
  /// Tells the worker of a new window it has the keyboard focus, and the
  /// window that had it (`before`) that it hasn't.
  void GiveFocusTo(WorkerId worker, std::uint32_t window,
                   const std::optional<WindowKey> &before);
  /// Tells the worker of the window that had the keyboard focus (`before`),
  /// when there is one still, that it hasn't, and damages its frame, which
  /// shows the focus.
  void TakeFocusFrom(const std::optional<WindowKey> &before);
  /// R26: an app's pop-up menu is placed above everything and takes the
  /// keyboard focus, or is closed at once when its owner lacks it.
  void ShowPopUp(WorkerState &state, const WindowKey &key,
                 const protocol::worker::Window &opened,
                 const std::optional<WindowKey> &before);
  /// R26: the core closes the app's pop-up itself: it is removed, the focus
  /// goes back, and the app is told with a `close`.
  void ClosePopUp(WindowKey key);
  /// R11: tells the stack which app is focused, so its panel windows show and
  /// the others' hide, and gives the workers the focus changes and the damage
  /// that follows. Whether the focus moved.
  bool SyncFocusedApp();
  /// Gives focus back where R72 and R26 say, then tells `AppSessions` the
  /// focused window, and lets the focused app's panel windows follow it.
  void SettleFocus();
  void Handle(WorkerState &state, const protocol::worker::WindowGone &gone);
  void Handle(WorkerState &state, const protocol::worker::Cursor &cursor);
  void Handle(WorkerState &state, const protocol::worker::Settled &settled);
  void Handle(WorkerState &state, const protocol::worker::Resized &resized);
  void Handle(WorkerState &state, const protocol::worker::WindowTitle &titled);
  /// Sends the window's worker a `resize` to the size the stack has for it,
  /// when R47 allows one now.
  void SendResize(const WindowKey &key);
  /// Tries again each `resize` a refused send left due.
  void RetryResizes();
  void UpdateCursor();
  void Handle(WorkerState &state, protocol::worker::Buffer &buffer);
  void RecordWorkerFrame(const WorkerState &state,
                         const protocol::worker::Frame &frame);
  void Handle(WorkerState &state, const protocol::worker::Frame &frame);
  void OnAppGone(WorkerState &state);
  /// The index of the found app the worker is the connection of.
  [[nodiscard]] std::optional<std::size_t> FoundAppOf(
      const WorkerState &state) const;
  /// Desktop R22, file-tracking R42: the focused app's menu set goes on to
  /// the desktop's worker as it comes, a message at a time.
  void OnMenusBegin(WorkerState &state);
  void OnMenu(WorkerState &state, const protocol::worker::Menu &menu);
  void OnMenuItems(WorkerState &state,
                   const protocol::worker::MenuItems &batch);
  void OnMenuItemsEnd(WorkerState &state,
                      const protocol::worker::MenuItemsEnd &end);
  void OnMenusEnd(WorkerState &state, const protocol::worker::MenusEnd &end);
  void PassOn(WorkerState &state, const CoreMessage &message);
  void Answer(const WorkerState &state, const AppSessions::Problem &problem);
  /// The worker of the connection that has been sent its opening messages
  /// and is not being killed, which is the one a message for its app may go
  /// to (desktop R28, R34).
  [[nodiscard]] std::optional<WorkerId> ReadyWorker(
      std::optional<AppId> connection) const;
  void Handle(const WorkerState &state,
              const protocol::worker::RaiseWindow &raise);
  void OnRouted(const Routed &routed);
  /// Sends the window's worker `message`, which came from input, and raises
  /// the window's input count when it is a counted event the connection took
  /// (steadier-speed-checks R20).
  void SendInput(Window &window, const CoreMessage &message);
  /// R29: whether the shortcuts take the event, which then goes no further.
  [[nodiscard]] bool TakenByShortcuts(const InputEvent &event, Millis now);
  void TrackKeyRepeat(const InputEvent &event, Millis now);
  void RepeatKey(Millis now);
  /// Switches to `variant`: nothing when it is the current one. Each started
  /// worker is sent `variant`, `requested` to `requester`'s alone (R4, R8).
  void SwitchVariant(Variant variant, std::optional<WorkerId> requester);
  /// A checked `set-variant` of a worker with the theme right (R4).
  void OnSetVariant(WorkerId worker, protocol::worker::ThemeVariant variant);
  [[nodiscard]] protocol::worker::ThemeVariant CurrentVariant() const;
  void CheckWatchdog(WorkerState &state);
  void ClearRestartMark(const WorkerState &state, Window &window);
  [[nodiscard]] Region CoveredAbove(const Window &window) const;
  void RemoveUnansweredCloses(Millis now);
  [[nodiscard]] static std::optional<Millis> KillDeadline(
      const WorkerState &state);
  void SetUnresponsive(WorkerId id, bool unresponsive);
  void SetNotResponding(WorkerState &state, bool marked);
  void MarkRecord();
  [[nodiscard]] const WorkerState *WorkerOf(const Window &window) const;
  [[nodiscard]] WindowRecord::PidOf PidOf() const;
  [[nodiscard]] WindowPredicate NotRespondingOf() const;
  void RemoveWindow(const WindowKey &key);
  void EraseWindow(const WindowKey &key);
  /// Takes the first and last of each event's calls: the model gives focus
  /// back where R72 and R26 say, and tells `AppSessions` the focused window,
  /// once, at the end of the event.
  class EventScope;
  void BeginEvent(std::optional<WorkerId> from);
  void EndEvent();
  /// Answers what a removal left: R72's move after the focused window went,
  /// R26's return after a menu closed.
  void ResolvePending();
  void TellFocus();
  /// R18: ends a found app's leftover connection, its worker and windows.
  void EndConnection(AppId app);
  void ShowPending(Window &window);
  [[nodiscard]] bool HoldsWindowOf(WorkerId id) const;
  [[nodiscard]] std::vector<WindowKey> KeysOf(WorkerId id) const;
  [[nodiscard]] std::vector<WindowKey> KeysOfApp(AppId app) const;

  // What AppSessions reads and does (desktop R13 to R21).
  [[nodiscard]] bool AtAppLimit() const override;
  [[nodiscard]] bool DesktopHeld() const override;
  [[nodiscard]] bool DesktopReady() const override;
  void StartBundle(std::size_t app, const FoundApp &found) override;
  void StartDesktop() override;
  void Signal(std::int32_t pid, std::int32_t signal) override;
  [[nodiscard]] bool SendToApp(std::size_t app,
                               const scene::KeptMessage &message) override;
  [[nodiscard]] bool SendToDesktop(const DesktopMessage &message) override;
  [[nodiscard]] bool SendMenus(std::size_t app) override;
  void RaiseAndFocus(const std::vector<WindowKey> &keys) override;
  void FocusWindow(const std::optional<WindowKey> &key) override;
  void CloseWindow(const WindowKey &key) override;
  void EndFoundApp(std::size_t app) override;
  void ForceEnd(std::size_t app) override;
  void AppStopped(std::size_t app) override;
  void EndDesktopConnection() override;
  void Print(const std::string &line) override;
  [[nodiscard]] bool WriteAppsRecord(const std::string &text) override;
  [[nodiscard]] std::string Reason(int error) const override;

  /// What a removal left to answer at the event's end: the focused window
  /// went (R72), or the last menu did, which reported the window that had
  /// keyboard focus before it (R26), kept while its worker's messages go on.
  struct PendingFocus {
    bool menu = false;
    WorkerId worker = 0;
    std::optional<WindowKey> returned;
  };

  // A start that failed in the action that made it: a found app's place in
  // dock order, or none for the desktop, and the errno.
  struct FailedStart {
    std::optional<std::size_t> app;
    int error = 0;
  };

  ScreenGeometry screen_;
  CoreOutput *output_;
  FrameStats *stats_;
  VariantStore *store_;
  PixelMapper *mapper_;
  Session session_;
  WindowStack stack_;
  AppTable apps_;
  WorkerTable workers_;
  InputRouter router_;
  WindowRecord record_;
  /// The key that repeats, and the window that had the keyboard when it was
  /// pressed (R36).
  KeyRepeat key_repeat_;
  std::optional<WindowKey> repeating_;
  std::string record_text_;
  std::map<WindowKey, Millis> closing_;
  /// Windows of a crashed worker that the new worker has yet to show a frame
  /// for (R42).
  std::set<WindowKey> restarting_;
  /// The pids of the test clients started and not yet ended (R19).
  std::set<std::int32_t> client_pids_;
  StartupQueue startup_{{}};
  std::string startup_file_;
  std::vector<FailedStart> failed_starts_;
  Millis now_ = 0;
  FocusTally tally_;
  std::optional<PendingFocus> pending_;
  /// The window `AppSessions` was last told had keyboard focus.
  std::optional<WindowKey> told_focus_;
  /// How many calls into the model are under way, and the worker whose
  /// message the outermost one is.
  int depth_ = 0;
  std::optional<WorkerId> event_from_;
  AppSessions sessions_;
  std::string desktop_bundle_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DISPLAY_MODEL_H_
