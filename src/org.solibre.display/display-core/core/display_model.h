// What the core keeps of its apps, workers and windows, and what it does with
// each message, input event and time that reaches it (R17 to R19, R34 to R37,
// R41): the model the edges drive, over the ports it sends through. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DISPLAY_MODEL_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DISPLAY_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "apps.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "frame_pump.h"
#include "input_events.h"
#include "pixels.h"
#include "protocol/seat.h"
#include "protocol/worker.h"
#include "router.h"
#include "scene.h"
#include "seat_queue.h"
#include "session.h"
#include "startup.h"
#include "window_record.h"
#include "windows.h"
#include "workers.h"

namespace solibre::display {

/// The messages the model sends a worker, which carry no descriptor: the
/// theme and the fonts go by `CoreOutput::SendTheme`.
using CoreMessage = std::variant<
    protocol::worker::Hello, protocol::worker::Start, protocol::worker::Variant,
    protocol::worker::Pointer, protocol::worker::Key, protocol::worker::Focus,
    protocol::worker::Close, protocol::worker::Sync, protocol::worker::Release>;

/// What the model does to the world: the edge implements it over the worker
/// channels, the seat helper, the kernel log and the runtime folder, and the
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
  /// by the edge (R6).
  virtual void Send(WorkerId worker, const CoreMessage &message) = 0;
  /// Sends the `theme`, in the variant the card is in, and then each `font`
  /// of R28.
  virtual void SendTheme(WorkerId worker,
                         protocol::worker::ThemeVariant variant) = 0;
  /// Makes the worker's channel and asks the helper for `start-worker` with
  /// the app's connection, answering for it with the purpose of starting
  /// that worker; the reason, if either step fails (R18).
  virtual std::expected<void, int> StartWorker(AppId app, WorkerId worker) = 0;
  /// Asks the helper to signal a process.
  virtual void Request(SeatPurpose purpose,
                       const protocol::seat::Signal &signal) = 0;
  /// Asks the helper to start the test client of the startup file's entry,
  /// answering for it with the purpose of starting that client; the reason, if
  /// it can't be asked (R20).
  virtual std::expected<void, int> StartTestClient(
      std::size_t entry, const std::string &title) = 0;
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
};

class DisplayModel final : public FrameSource, public WorkerEvents {
 public:
  using Millis = std::int64_t;

  /// How long a worker has to close a window after `close` is sent, and how
  /// long one that missed its sync deadline has to answer before it is killed.
  static constexpr Millis kCloseWait = 3000;
  static constexpr Millis kKillWait = 3000;

  DisplayModel(const ScreenGeometry &screen, Theme theme, TextShaper &shaper,
               PixelMapper &mapper, CoreOutput &output);

  /// The test clients the startup file names, to start in order (R20): the
  /// first at the next `OnTime`, and each next when the previous one's window
  /// is shown or 5 seconds after it was started.
  void SetStartup(std::vector<std::string> titles);
  /// An app connected from the peer process `peer_pid`: its id, or nothing
  /// at the limit of 16, when the edge closes the connection unread (R17).
  [[nodiscard]] std::optional<AppId> OnAppConnection(std::int32_t peer_pid);
  /// The edge holds the connection: starts the app's worker (R18).
  void OnAppAdopted(AppId app, Millis now);
  /// The helper answered the request the purpose names.
  void OnSeatReply(const SeatPurpose &purpose,
                   const protocol::seat::Reply &reply, Millis now);
  /// The helper says a process ended.
  void OnEnded(const protocol::seat::Ended &ended, Millis now);
  void OnProtocolError(WorkerId id, const std::string &problem) override;
  void OnChannelClosed(WorkerId id) override;
  void OnWorker(WorkerId id, protocol::worker::FromWorker message,
                Millis now) override;
  /// An input event: the pointer moves first, then the router sends the event
  /// to the card, to a window's worker, or to a move or a close (R38 to R40).
  void OnInput(const InputEvent &event, Millis now);
  /// Sends `close` to the window's worker, and removes the window if it is
  /// still there 3 seconds later (R41).
  void CloseWindow(const WindowKey &key, Millis now);
  void OnTime(Millis now) override;

  [[nodiscard]] bool WantsFrame() const override;
  [[nodiscard]] Frame BuildFrame(std::size_t buffer) override;
  void FrameShown(std::size_t buffer) override;
  [[nodiscard]] std::optional<Millis> NextDeadline() const override;

  [[nodiscard]] const WindowStack &Windows() const { return stack_; }
  [[nodiscard]] const SceneState &Card() const { return session_.State(); }
  [[nodiscard]] std::optional<WindowKey> CloseHovered() const {
    return router_.CloseHovered();
  }
  [[nodiscard]] std::size_t AppCount() const { return apps_.Size(); }
  [[nodiscard]] std::size_t WorkerCount() const { return workers_.Size(); }

 private:
  enum class Kill { kNone, kQuiet, kCrash };
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record of the model's.
  struct Process {
    std::int32_t pid = 0;
    bool hello = false;
    bool app_gone = false;
    bool unresponsive = false;
    Kill kill = Kill::kNone;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  void StartWorkerFor(AppId app);
  void FailStart(AppId app, WorkerId id);
  void OnCrash(AppId app, const protocol::seat::Ended &ended);
  void RemoveAppWindows(AppId app);
  void Recreate(WorkerState &state, Window &window,
                const protocol::worker::Window &opened);
  void SyncAfterSend(WorkerState &state);
  void SendTo(WorkerId id, const CoreMessage &message);
  void KillWorker(WorkerId id, Kill kind);
  /// R41: kills a worker left with no window and closes its app connection.
  void EndWorker(WorkerId id);
  void Dispatch(WorkerState &state, protocol::worker::FromWorker &message);
  void Handle(WorkerState &state, const protocol::worker::Window &opened);
  void Handle(WorkerState &state, const protocol::worker::WindowGone &gone);
  void Handle(WorkerState &state, protocol::worker::Buffer &buffer);
  void Handle(WorkerState &state, const protocol::worker::Frame &frame);
  void OnAppGone(WorkerState &state);
  void OnRouted(const Routed &routed);
  void SendVariant();
  [[nodiscard]] protocol::worker::ThemeVariant CurrentVariant() const;
  void CheckWatchdog(WorkerId id, Process &process);
  void ClearRestartMark(const WorkerState &state, Window &window);
  [[nodiscard]] Region CoveredAbove(const Window &window) const;
  void RemoveUnansweredCloses(Millis now);
  [[nodiscard]] std::optional<Millis> KillDeadline(
      WorkerId id, const Process &process) const;
  void SetUnresponsive(WorkerId id, bool unresponsive);
  void MarkRecord();
  [[nodiscard]] WindowRecord::PidOf PidOf() const;
  void RemoveWindow(const WindowKey &key);
  void ShowPending(Window &window);
  [[nodiscard]] bool HoldsWindowOf(WorkerId id) const;
  [[nodiscard]] std::vector<WindowKey> KeysOf(WorkerId id) const;
  [[nodiscard]] std::vector<WindowKey> KeysOfApp(AppId app) const;

  ScreenGeometry screen_;
  CoreOutput *output_;
  PixelMapper *mapper_;
  Session session_;
  WindowStack stack_;
  AppTable apps_;
  WorkerTable workers_;
  InputRouter router_;
  WindowRecord record_;
  std::string record_text_;
  std::map<WorkerId, Process> processes_;
  std::map<WindowKey, Millis> closing_;
  /// Windows of a crashed worker that the new worker has yet to show a frame
  /// for (R42).
  std::set<WindowKey> restarting_;
  std::vector<std::string> startup_titles_;
  StartupQueue startup_{{}};
  Millis now_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DISPLAY_MODEL_H_
