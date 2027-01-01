// The toolkit's loop as a pure driver over ports (toolkit-demo R52 to R57): it
// owns the session, the dispatch of the worker's messages, the timers and the
// post queue, and ends each turn by flushing every changed window as one
// transaction. It knows no widget and makes no system call.
#ifndef SOLIBRE_TOOLKIT_CORE_TOOLKIT_CORE_H_
#define SOLIBRE_TOOLKIT_CORE_TOOLKIT_CORE_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "active_stack.h"
#include "box_presses.h"
#include "desktop_events.h"
#include "desktop_port.h"
#include "dispatch.h"
#include "events.h"
#include "field_texts.h"
#include "pop_up_answers.h"
#include "ports.h"
#include "post_queue.h"
#include "protocol/app.h"
#include "text_layouts.h"
#include "timers.h"
#include "watches.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

class ToolkitCore {
 public:
  /// A loop over `platform`, which tells `app` of each window that has gone.
  /// Both outlive it.
  ToolkitCore(Platform &platform, AppEvents &app);

  ToolkitCore(const ToolkitCore &) = delete;
  ToolkitCore &operator=(const ToolkitCore &) = delete;
  ToolkitCore(ToolkitCore &&) = delete;
  ToolkitCore &operator=(ToolkitCore &&) = delete;
  ~ToolkitCore() = default;

  /// A window id no window of this loop has had, from 1.
  [[nodiscard]] std::uint32_t NextWindowId() { return next_window_++; }
  /// How many windows are registered.
  [[nodiscard]] std::size_t WindowCount() const { return windows_.size(); }
  /// The device pixels of the registered windows, at `scale`.
  [[nodiscard]] std::int64_t WindowPixels(double scale) const;
  /// How many of the registered windows are of the kind.
  [[nodiscard]] std::size_t WindowCountOf(WindowKind kind) const;
  /// The change count the windows' models share, which each turn's
  /// transaction ends.
  [[nodiscard]] PendingChanges &Changes() { return changes_; }

  /// Puts a window's model under the loop's care, until its destruction was
  /// sent or `Unregister`. The caller keeps it alive that long.
  void Register(WindowModel &model);
  /// Forgets a window whose object is going.
  void Unregister(std::uint32_t window);
  /// Asks for the window to be destroyed at the end of this turn.
  void CloseWindow(std::uint32_t window);
  /// Whether the window is to be destroyed at the end of this turn.
  [[nodiscard]] bool IsClosing(std::uint32_t window) const {
    return closing_.contains(window);
  }

  /// Which undo stack each window has, and which is active (toolkit-parts
  /// R50).
  [[nodiscard]] ActiveStack &Stacks() { return stacks_; }

  /// What hears the desktop's messages, which keeps them until it has a
  /// handler (desktop R51).
  [[nodiscard]] DesktopEvents &Desktop() { return desktop_; }
  /// What takes the desktop's requests, which the turn sends (desktop R51).
  [[nodiscard]] DesktopPort &DesktopRequests() { return requests_; }

  /// What waits for the answers of the app's open pop-up menus (R25, R27).
  [[nodiscard]] PopUpAnswers &PopUps() { return pop_ups_; }

  /// Runs `function` on the loop's thread, in the order posted, after the
  /// worker's messages of a turn. From any thread.
  void Post(std::function<void()> function);
  /// Runs `function` on the loop's thread once `delay` has passed; the handle
  /// names the timer for `CancelTimer`.
  TimerHandle After(std::chrono::milliseconds delay,
                    std::function<void()> function);
  /// Stops the timer `handle` names, if it still waits.
  void CancelTimer(const TimerHandle &handle) { timers_.Cancel(handle); }
  /// How many timers wait, for the tests.
  [[nodiscard]] std::size_t TimersWaiting() const { return timers_.Waiting(); }
  /// Ends `Run` with `code` at the end of the turn. The first code stands.
  void Quit(int code);
  /// Closes every window at the end of this turn (desktop R47).
  void CloseAll();

  /// Takes turns until the worker's first `environment` has come (desktop
  /// R51); false when the connection ended before it did.
  [[nodiscard]] bool AwaitEnvironment();

  /// One turn: the received messages in order through the session and the
  /// dispatch, a `pong` in the place of each `ping`; then the posted
  /// functions in order; then the timers that are due; then every changed
  /// window's flush, the app's menus and the destruction of each closed
  /// window as one transaction with one `commit`, none when nothing changed;
  /// then the app is told of each window closed. The status once the loop is
  /// to end.
  [[nodiscard]] std::optional<int> Turn(Received &received);
  [[nodiscard]] std::optional<int> Turn(Received &&received) {
    Received owned = std::move(received);
    return Turn(owned);
  }

  /// The text layout the worker's theme and fonts make (R44).
  [[nodiscard]] TextLayouts &Layouts() { return layouts_; }

  /// The text input of the plain fields (file-tracking R39, R40).
  [[nodiscard]] FieldTexts &Texts() { return field_texts_; }
  /// Marks lost the press on the box `node`, which left `window`
  /// (canvas-slider R9). It ends at the turn's end.
  void BoxLeft(std::uint32_t window, std::uint32_t node) {
    presses_.Lose(window, node);
  }

  /// Sends what the app made since the session began, once, then waits, up
  /// to the next timer, and takes turns until a status: `Quit`'s code, 1 when
  /// the connection ends or a send fails. The last window going ends nothing
  /// (desktop R46).
  [[nodiscard]] int Run();

  /// The `open`s kept while the app took none, at most 8 in the order they
  /// came, then none (text-editor R15).
  [[nodiscard]] std::vector<std::string> TakeOpens() {
    return std::exchange(opens_, {});
  }

  /// Why the connection failed, when it did: the cause the platform gave, in a
  /// line with no newline. Empty while it has not, and when it ended in order.
  [[nodiscard]] const std::string &Failure() const { return failure_; }

  /// The descriptors the app watches (toolkit-parts R17), which outlive the
  /// loop for as long as a watch the app holds does.
  [[nodiscard]] const std::shared_ptr<Watches> &Watched() { return watches_; }

  /// The time now, by the platform's clock.
  [[nodiscard]] TimePoint Now() { return platform_->Time().Now(); }

  /// The earliest timer.
  [[nodiscard]] std::optional<TimePoint> NextDeadline() const {
    return timers_.Next();
  }

 private:
  void Handle(const display::protocol::app::FromWorker &message);
  /// Takes the theme and fonts the worker sent for the text layout, which
  /// hold descriptors to move out; whether `message` was one of them.
  bool TakeText(display::protocol::app::FromWorker &message);
  void OnSession(const display::protocol::app::Session &session);
  /// Fails the connection when the display's version is not one the
  /// toolkit speaks.
  void CheckHello(const display::protocol::app::Hello &hello);
  /// Fails the connection when a window could not seal a text area's copy
  /// again.
  void CheckTextKept(WindowModel &model);
  void AnswerRefusedGrids(WindowModel &model);
  /// The display's request that the app quit: it does when the app says
  /// so.
  void OnQuitRequest();
  /// Carries out a message that is the app's own to hear: a request to quit,
  /// reopen or open settings, an item picked, a document to open. Whether it
  /// was one.
  [[nodiscard]] bool HandleForApp(
      const display::protocol::app::FromWorker &message);
  /// Hears a pop-up menu's answer or an undo the active stack orders. Whether
  /// it was one.
  [[nodiscard]] bool HandleForStacks(
      const display::protocol::app::FromWorker &message);
  /// Keeps a document to open. Whether it was one.
  [[nodiscard]] bool HandleOpen(
      const display::protocol::app::FromWorker &message);
  void RunPosted();
  void RunTimers();
  void RunWatches(const std::vector<int> &ready);
  void Flush();
  void AnswerGonePopUps(std::vector<Outbound> &requests);
  [[nodiscard]] bool PopUpCanOpen(
      const display::protocol::app::OpenPopUp &open) const;
  void Fail(const std::string &cause);
  void DestroyClosed();
  // The node a window's node id names, or null, as it is for a closing window.
  [[nodiscard]] const NodeState *FindOpen(std::uint32_t window,
                                          std::uint32_t node) const;
  // Ends each press on a box lost since the last turn (canvas-slider R9).
  void EndLostPresses();
  [[nodiscard]] bool Send(const Outbound &outbound);
  [[nodiscard]] bool SendAll(const std::vector<Outbound> &messages);

  Platform *platform_;
  AppEvents *app_;
  Timers timers_;
  PostQueue posts_;
  std::shared_ptr<Watches> watches_ = std::make_shared<Watches>();
  PendingChanges changes_;
  WindowMap windows_;
  std::set<std::uint32_t> closing_;
  std::vector<std::string> opens_;
  ActiveStack stacks_;
  // Each window's one press on a box, which dispatch_ feeds.
  BoxPresses presses_;
  Dispatch dispatch_;
  DesktopEvents desktop_;
  DesktopPort requests_;
  TextLayouts layouts_;
  FieldTexts field_texts_;
  PopUpAnswers pop_ups_;
  std::optional<int> status_;
  std::string failure_;
  std::uint32_t next_window_ = 1;
  // Whether the worker's session has begun, so transactions are sent, and
  // whether its first `environment` has come.
  bool joined_ = false;
  bool environment_seen_ = false;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TOOLKIT_CORE_H_
