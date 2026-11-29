#include "display_model.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "app_sessions.h"
#include "apps.h"
#include "decorations.h"
#include "desktop_feed.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "focus_rules.h"
#include "found_apps.h"
#include "frame_stats.h"
#include "input_events.h"
#include "messages.h"
#include "overloaded.h"
#include "pixels.h"
#include "process_queue.h"
#include "protocol/processes.h"
#include "protocol/worker.h"
#include "router.h"
#include "scene.h"
#include "scene/kept_messages.h"
#include "session.h"
#include "startup.h"
#include "window_record.h"
#include "windows.h"
#include "workers.h"

namespace solibre::display {

namespace {

namespace processes = protocol::processes;
namespace worker = protocol::worker;

constexpr std::uint8_t kSigKill = 9;

// The desktop's service bundle (desktop R31), which its `start` names.
constexpr const char *kDesktopBundle =
    "/system/current/services/org.solibre.desktop";

// A helper's reply to a start as `AppSessions` reads it: the pid, or the errno.
AppSessions::Reply AsResult(const processes::Reply &reply) {
  if (reply.status == processes::ReplyStatus::kOk) {
    return static_cast<std::int32_t>(reply.value);
  }
  return std::unexpected(static_cast<int>(reply.value));
}

// The core's own kind of a window the wire names.
WindowKind KindOf(worker::WindowKind kind) {
  switch (kind) {
    case worker::WindowKind::kBar:
      return WindowKind::kBar;
    case worker::WindowKind::kDock:
      return WindowKind::kDock;
    case worker::WindowKind::kMenu:
      return WindowKind::kMenu;
    case worker::WindowKind::kNormal:
      break;
  }
  return WindowKind::kNormal;
}

// A content box in logical units, in device pixels.
PixelRect DeviceBox(const PixelRect &units, double scale) {
  return {DevicePixels(units.x, scale), DevicePixels(units.y, scale),
          DevicePixels(units.width, scale), DevicePixels(units.height, scale)};
}

}  // namespace

DisplayModel::DisplayModel(const ScreenGeometry &screen, Theme theme,
                           TextShaper &shaper, PixelMapper &mapper,
                           CoreOutput &output, FrameStats &stats)
    : screen_(screen),
      output_(&output),
      stats_(&stats),
      mapper_(&mapper),
      session_(screen, std::move(theme), shaper),
      stack_(screen.LogicalWidth(), screen.LogicalHeight(), screen.scale),
      sessions_(*this, *this) {}

std::optional<AppId> DisplayModel::OnAppConnection(std::int32_t peer_pid) {
  return apps_.Add(peer_pid);
}

void DisplayModel::OnAppAdopted(AppId app, Millis now) {
  now_ = now;
  StartWorkerFor(app);
}

// The folder the connection's start was made from (desktop R42): a found
// app's bundle, the desktop's service bundle, none for any other connection.
std::string DisplayModel::BundleOf(AppId app) const {
  const AppState *state = apps_.Find(app);
  if (state == nullptr) {
    return "";
  }
  if (state->kind == Connection::kDesktop) {
    return kDesktopBundle;
  }
  if (state->kind == Connection::kFoundApp) {
    return sessions_.Apps().Apps().At(state->index).path;
  }
  return "";
}

void DisplayModel::StartWorkerFor(AppId app) {
  const bool desktop = apps_.Find(app)->kind == Connection::kDesktop;
  const WorkerId id = workers_.Add(app, screen_.scale, desktop).Id();
  apps_.Find(app)->worker = id;
  if (const auto started = output_->StartWorker(app, id); !started) {
    output_->Print(CannotStartWorkerMessage(output_->Reason(started.error())));
    FailStart(app, id);
  }
}

void DisplayModel::FailStart(AppId app, WorkerId id) {
  output_->CloseChannel(id);
  workers_.Remove(id);
  EndApp(app);
}

void DisplayModel::RemoveAppWindows(AppId app) {
  for (const WindowKey &key : KeysOfApp(app)) {
    RemoveWindow(key);
  }
}

void DisplayModel::ForgetApp(AppId app) {
  RemoveAppWindows(app);
  apps_.Remove(app);
}

void DisplayModel::EndApp(AppId app) {
  ForgetApp(app);
  output_->CloseApp(app);
}

void DisplayModel::SetStartup(std::vector<StartupEntry> entries,
                              std::string file) {
  startup_ = StartupQueue(std::move(entries));
  startup_file_ = std::move(file);
}

void DisplayModel::SetApps(FoundApps apps) {
  sessions_.SetApps(std::move(apps));
}

void DisplayModel::OnProcessReply(const ProcessPurpose &purpose,
                                  const processes::Reply &reply, Millis now) {
  now_ = now;
  if (const auto *started = std::get_if<StartsApp>(&purpose)) {
    const StartupEntry *app = startup_.At(started->entry);
    if (reply.status == processes::ReplyStatus::kOk) {
      client_pids_.insert(static_cast<std::int32_t>(reply.value));
    } else if (app != nullptr) {
      output_->Print(CannotStartTestClientMessage(
          app->text, output_->Reason(static_cast<int>(reply.value))));
    }
    return;
  }
  if (const auto *bundle = std::get_if<StartsBundle>(&purpose)) {
    sessions_.OnBundleReply(bundle->index, AsResult(reply), now);
    AnswerFailedStarts(now);
    return;
  }
  if (std::holds_alternative<StartsDesktop>(purpose)) {
    sessions_.OnDesktopReply(AsResult(reply), now);
    AnswerFailedStarts(now);
    return;
  }
  const auto *starts = std::get_if<StartsWorker>(&purpose);
  WorkerState *state =
      starts == nullptr ? nullptr : workers_.Find(starts->worker);
  if (state == nullptr) {
    return;
  }
  const WorkerId id = state->Id();
  if (reply.status != processes::ReplyStatus::kOk) {
    output_->Print(CannotStartWorkerMessage(
        output_->Reason(static_cast<int>(reply.value))));
    FailStart(state->App(), id);
    return;
  }
  state->SetPid(static_cast<std::int32_t>(reply.value));
  if (state->Killing() != Kill::kNone) {
    output_->Request(SignalsWorker{id},
                     processes::Signal{state->Pid(), kSigKill});
    return;
  }
  // The opening messages are one send for the sync.
  output_->Send(id, worker::Hello{worker::kMinVersion, worker::kMaxVersion});
  output_->Send(id, worker::Start{apps_.NextSession(state->App()),
                                  state->Desktop(), BundleOf(state->App())});
  output_->Send(
      id, worker::Screen{screen_.LogicalWidth(), screen_.LogicalHeight()});
  output_->SendTheme(id, CurrentVariant());
  SyncAfterSend(*state);
}

void DisplayModel::SyncAfterSend(WorkerState &state) {
  if (const auto serial = state.Clock().AfterSend(now_)) {
    output_->Send(state.Id(), worker::Sync{*serial});
  }
}

bool DisplayModel::SendTo(WorkerId id, const CoreMessage &message) {
  // A window that loses keyboard focus loses the key that repeats (R36).
  if (const auto *focus = std::get_if<worker::Focus>(&message);
      focus != nullptr && !focus->focused) {
    key_repeat_.FocusLost();
  }
  WorkerState *state = workers_.Find(id);
  if (state == nullptr) {
    return false;
  }
  const bool taken = output_->Send(id, message);
  if (taken && !std::holds_alternative<worker::Sync>(message) &&
      !std::holds_alternative<worker::Release>(message)) {
    SyncAfterSend(*state);
  }
  return taken;
}

void DisplayModel::KillWorker(WorkerId id, Kill kind) {
  WorkerState *state = workers_.Find(id);
  if (state == nullptr || state->Killing() != Kill::kNone) {
    return;
  }
  state->MarkKill(kind);
  if (state->Pid() != 0) {
    output_->Request(SignalsWorker{id},
                     processes::Signal{state->Pid(), kSigKill});
  }
}

// A worker that breaks a rule is condemned once: one line, one kill, and its
// channel is closed, so nothing it sent after is read.
void DisplayModel::OnProtocolError(WorkerId id, const std::string &problem) {
  const WorkerState *state = workers_.Find(id);
  if (state == nullptr || state->Killing() != Kill::kNone) {
    return;
  }
  output_->Print(WorkerProblemMessage(state->Pid(), problem));
  KillWorker(id, Kill::kCrash);
  output_->CloseChannel(id);
}

// Ends the worker with no line and no new worker (R41), and closes the app's
// copy. A worker already being killed for a crash keeps its line (R47) but
// starts no worker for an app that has nothing to show.
void DisplayModel::EndWorker(WorkerId id) {
  WorkerState *state = workers_.Find(id);
  if (state == nullptr || state->Killing() == Kill::kQuiet ||
      state->Killing() == Kill::kCrashQuiet) {
    return;
  }
  if (state->Killing() == Kill::kNone) {
    KillWorker(id, Kill::kQuiet);
  } else {
    state->MarkKill(Kill::kCrashQuiet);
  }
  output_->CloseApp(state->App());
}

void DisplayModel::EndIfEmpty(AppId app) {
  const AppState *state = apps_.Find(app);
  if (state != nullptr && state->worker && KeysOfApp(app).empty()) {
    EndWorker(*state->worker);
  }
}

void DisplayModel::ReleaseHeld(WorkerId id,
                               const std::vector<std::uint32_t> &buffers) {
  for (const std::uint32_t buffer : buffers) {
    SendTo(id, worker::Release{buffer});
  }
}

bool DisplayModel::HoldsWindowOf(WorkerId id) const {
  return std::ranges::any_of(stack_.BottomToTop(), [id](const Window &window) {
    return window.worker == id;
  });
}

void DisplayModel::OnChannelClosed(WorkerId id) {
  KillWorker(id, Kill::kCrash);
}

processes::Claim DisplayModel::HeldProcesses() const {
  processes::Claim claim;
  for (const WorkerState &state : workers_.All()) {
    if (state.Pid() != 0) {
      claim.workers.push_back(processes::Process{state.Pid()});
    }
  }
  for (const std::int32_t pid : client_pids_) {
    claim.apps.push_back(processes::Process{pid});
  }
  for (const std::int32_t pid : sessions_.Pids()) {
    claim.apps.push_back(processes::Process{pid});
  }
  if (sessions_.DesktopPid() != 0) {
    claim.desktop.push_back(processes::Process{sessions_.DesktopPid()});
  }
  return claim;
}

void DisplayModel::OnEnded(const processes::Ended &reported, Millis now) {
  now_ = now;
  client_pids_.erase(reported.pid);
  sessions_.OnEnded(reported.pid, now);
  const WorkerState *state = workers_.FindByPid(reported.pid);
  if (state == nullptr) {
    return;
  }
  const WorkerId id = state->Id();
  const processes::Ended ended = AsReported(reported, *state);
  const Kill kill = state->Killing();
  const AppId app = state->App();
  output_->RemoveReconnectSocket(ended.pid);
  output_->CloseChannel(id);
  workers_.Remove(id);
  if (kill == Kill::kQuiet || kill == Kill::kCrashQuiet) {
    if (kill == Kill::kCrashQuiet) {
      output_->Print(WorkerEndedMessage(ended.pid, ended.how, ended.value));
    }
    // The app is gone, or has no window: what it was awaited to show goes too.
    ForgetApp(app);
  } else if (kill == Kill::kNone && ended.how == processes::EndedHow::kExited &&
             ended.value == 0) {
    EndApp(app);
  } else {
    OnCrash(app, ended);
  }
}

// R20: a worker that is `gone` exited with status 0 when it has held a window
// and holds none now, and crashed otherwise.
processes::Ended DisplayModel::AsReported(const processes::Ended &reported,
                                          const WorkerState &state) const {
  processes::Ended ended = reported;
  if (ended.how == processes::EndedHow::kGone && state.HeldWindow() &&
      !HoldsWindowOf(state.Id())) {
    ended.how = processes::EndedHow::kExited;
    ended.value = 0;
  }
  return ended;
}

void DisplayModel::OnCrash(AppId app, const processes::Ended &ended) {
  output_->Print(WorkerEndedMessage(ended.pid, ended.how, ended.value));
  if (apps_.RecordCrash(app, now_)) {
    output_->Print(KeepsFailingMessage(apps_.Find(app)->peer_pid));
    EndApp(app);
    return;
  }
  std::vector<std::uint32_t> awaited;
  for (const WindowKey &key : KeysOfApp(app)) {
    Window *window = stack_.Find(key);
    window->unresponsive = true;
    session_.DamageUnits(FrameOf(window->content));
    restarting_.insert(key);
    awaited.push_back(key.id);
  }
  apps_.AwaitWindows(app, awaited, now_);
  MarkRecord();
  StartWorkerFor(app);
}

void DisplayModel::OnWorker(WorkerId id, worker::FromWorker message,
                            Millis now) {
  now_ = now;
  WorkerState *state = workers_.Find(id);
  // A worker the core has asked to kill is not served any more.
  if (state == nullptr || state->Killing() != Kill::kNone) {
    return;
  }
  const auto *hello = std::get_if<worker::Hello>(&message);
  if (!state->Agreed()) {
    if (hello == nullptr) {
      OnProtocolError(id, "first message is not hello");
    } else if (!worker::Agree(*hello)) {
      OnProtocolError(id, "no common version");
    } else {
      state->MarkAgreed();
    }
    return;
  }
  if (hello != nullptr) {
    return;
  }
  if (state->Ignores(message)) {
    // A frame of a window the core removed: its buffer is free again.
    if (const auto *frame = std::get_if<worker::Frame>(&message)) {
      SendTo(id, worker::Release{frame->buffer});
    }
    return;
  }
  if (const auto problem = state->Check(message)) {
    OnProtocolError(id, *problem);
    return;
  }
  Dispatch(*state, message);
}

void DisplayModel::Dispatch(WorkerState &state, worker::FromWorker &message) {
  std::visit(
      Overloaded{
          [](const worker::Hello &) {},
          [&](const worker::Synced &synced) {
            if (const auto next = state.Clock().Synced(synced.serial, now_)) {
              output_->Send(state.Id(), worker::Sync{*next});
            }
            SetUnresponsive(state.Id(), false);
          },
          [&](const worker::Window &window) { Handle(state, window); },
          [&](const worker::WindowGone &gone) { Handle(state, gone); },
          [&](worker::Buffer &buffer) { Handle(state, buffer); },
          [&](const worker::Frame &frame) { Handle(state, frame); },
          [&](const worker::Cursor &cursor) { Handle(state, cursor); },
          [&](const worker::Resized &resized) { Handle(state, resized); },
          [&](const worker::AppGone &) { OnAppGone(state); },
          [&](const worker::NotResponding &) { SetNotResponding(state, true); },
          [&](const worker::Responding &) { SetNotResponding(state, false); },
      },
      message);
}

void DisplayModel::Handle(WorkerState &state, const worker::Window &opened) {
  const WorkerId id = state.Id();
  const WindowKey key{state.App(), opened.window};
  if (Window *existing = stack_.Find(key)) {
    Recreate(state, *existing, opened);
    return;
  }
  const std::optional<WindowKey> before = stack_.Focused();
  if (opened.kind != worker::WindowKind::kNormal) {
    ShowDesktopWindow(state, key, opened, before);
    return;
  }
  Window *window = stack_.Place(key, opened.title, opened.width, opened.height);
  if (window == nullptr) {
    return;
  }
  window->worker = id;
  window->min_width = opened.min_width;
  window->min_height = opened.min_height;
  window->resizable = opened.resizable;
  startup_.FirstWindowShown();
  state.OnWindow(opened);
  session_.DamageUnits(FrameOf(window->content));
  MarkRecord();
  if (before) {
    if (const Window *lost = stack_.Find(*before)) {
      session_.DamageUnits(FrameGeometry(lost->content).title_bar);
      SendTo(lost->worker, worker::Focus{before->id, false});
    }
  }
  SendTo(id, worker::Focus{opened.window, true});
}

// Desktop R35: a window of the desktop is placed where it says, above the
// others and not focused, but for a `menu`, which takes keyboard focus while
// the stack remembers the window that had it (R26).
void DisplayModel::ShowDesktopWindow(WorkerState &state, const WindowKey &key,
                                     const worker::Window &opened,
                                     const std::optional<WindowKey> &before) {
  const PixelRect place{opened.x, opened.y, opened.width, opened.height};
  Window *window =
      stack_.PlaceDesktop(key, KindOf(opened.kind), opened.title, place);
  if (window == nullptr) {
    return;
  }
  window->worker = state.Id();
  startup_.FirstWindowShown();
  state.OnWindow(opened);
  session_.DamageUnits(window->content);
  if (opened.kind != worker::WindowKind::kMenu) {
    return;
  }
  if (const Window *lost = before ? stack_.Find(*before) : nullptr) {
    session_.DamageUnits(FrameOfWindow(*lost));
    SendTo(lost->worker, worker::Focus{lost->key.id, false});
  }
  SendTo(state.Id(), worker::Focus{opened.window, true});
}

void DisplayModel::Handle(WorkerState &state, const worker::Cursor &cursor) {
  if (Window *window = stack_.Find(WindowKey{state.App(), cursor.window})) {
    window->cursor = cursor.shape;
    UpdateCursor();
  }
}

// The cursor is the shape R50 gives for what is under the pointer, and the
// two-headed arrow of the edge being resized until the release.
void DisplayModel::UpdateCursor() {
  if (const auto edge = router_.ResizeGrab()) {
    session_.SetCursorShape(InputRouter::CursorForEdge(*edge));
    return;
  }
  const PointF device = session_.PointerPosition();
  const PointF position{device.x / screen_.scale, device.y / screen_.scale};
  const std::optional<Hit> hit = stack_.At(position);
  const Window *window = hit ? stack_.Find(hit->window) : nullptr;
  session_.SetCursorShape(InputRouter::CursorFor(
      hit, window == nullptr ? worker::CursorShape::kArrow : window->cursor));
}

void DisplayModel::Handle(WorkerState &state, const worker::Resized &resized) {
  state.OnResized(resized);
  SendResize(WindowKey{state.App(), resized.window});
}

void DisplayModel::SendResize(const WindowKey &key) {
  const Window *window = stack_.Find(key);
  WorkerState *state =
      window == nullptr ? nullptr : workers_.Find(window->worker);
  if (state == nullptr || state->Killing() != Kill::kNone) {
    return;
  }
  const auto size = state->NextResize(
      key.id, WindowSize{window->content.width, window->content.height}, now_);
  if (!size) {
    return;
  }
  const bool taken =
      SendTo(state->Id(), worker::Resize{key.id, size->width, size->height});
  state->ResizeSent(key.id, *size, taken, now_);
}

void DisplayModel::RetryResizes() {
  for (const WorkerState &state : workers_.All()) {
    if (state.Killing() != Kill::kNone) {
      continue;
    }
    for (const std::uint32_t window : state.ResizesDue(now_)) {
      SendResize(WindowKey{state.App(), window});
    }
  }
}

void DisplayModel::Recreate(WorkerState &state, Window &window,
                            const worker::Window &opened) {
  session_.DamageUnits(FrameOf(window.content));
  window.worker = state.Id();
  window.title = opened.title;
  window.min_width = opened.min_width;
  window.min_height = opened.min_height;
  window.resizable = opened.resizable;
  window.buffer = 0;
  state.OnWindow(opened);
  apps_.Recreated(state.App(), opened.window);
  session_.DamageUnits(FrameOf(window.content));
  if (stack_.Focused() == window.key) {
    SendTo(state.Id(), worker::Focus{opened.window, true});
  }
  // The window keeps the size the core shows, and its new worker is told to
  // make it at that size when it made it at another (R47).
  SendResize(window.key);
  MarkRecord();
}

void DisplayModel::Handle(WorkerState &state, const worker::WindowGone &gone) {
  const WorkerId id = state.Id();
  state.OnWindowGone(gone.window);
  RemoveWindow(WindowKey{state.App(), gone.window});
  if (state.AppGone() && !HoldsWindowOf(id)) {
    EndWorker(id);
  }
}

void DisplayModel::Handle(WorkerState &state, worker::Buffer &buffer) {
  auto lease = mapper_->Map(
      std::move(buffer.pixels),
      PixelSize{static_cast<int>(buffer.width), static_cast<int>(buffer.height),
                static_cast<int>(buffer.stride)});
  if (!lease) {
    OnProtocolError(state.Id(), lease.error());
    return;
  }
  state.OnBuffer(buffer, std::move(*lease));
}

// Counts the frame by its draw time, as full when its damage covers more than
// half its buffer.
void DisplayModel::RecordWorkerFrame(const WorkerState &state,
                                     const worker::Frame &frame) {
  Region damage;
  for (const worker::Rect &rect : frame.damage) {
    damage.Add(PixelRect{rect.x, rect.y, rect.width, rect.height});
  }
  const bool full = damage.Area() * 2 > state.BufferPixels(frame.buffer);
  stats_->RecordWorker(full, frame.draw_time);
}

void DisplayModel::Handle(WorkerState &state, const worker::Frame &frame) {
  Window *window = stack_.Find(WindowKey{state.App(), frame.window});
  if (window == nullptr) {
    return;
  }
  RecordWorkerFrame(state, frame);
  if (const auto replaced = state.OnFrame(frame)) {
    SendTo(state.Id(), worker::Release{*replaced});
  }
  ClearRestartMark(state, *window);
  const PixelRect box = DeviceBox(window->content, screen_.scale);
  const PixelRect screen{0, 0, screen_.width, screen_.height};
  const Region above = CoveredAbove(*window);
  bool on_screen = false;
  for (const worker::Rect &rect : frame.damage) {
    const PixelRect cut = Intersect(
        PixelRect{box.x + rect.x, box.y + rect.y, rect.width, rect.height},
        box);
    session_.Damage(cut);
    const PixelRect visible = Intersect(cut, screen);
    on_screen = on_screen || (!visible.Empty() && !above.Covers(visible));
  }
  if (!on_screen) {
    ShowPending(*window);
  }
}

// A first frame of a restarted worker, from a worker that answers, lifts the
// window's mark.
void DisplayModel::ClearRestartMark(const WorkerState &state, Window &window) {
  if (restarting_.erase(window.key) > 0 && !state.Unresponsive() &&
      !state.AppGone()) {
    window.unresponsive = false;
    session_.DamageUnits(FrameOf(window.content));
    MarkRecord();
  }
}

// What the windows above this one cover of the screen, in device pixels.
Region DisplayModel::CoveredAbove(const Window &window) const {
  Region above;
  const auto &stacked = stack_.BottomToTop();
  for (auto it = std::ranges::find(stacked, window.key, &Window::key);
       it != stacked.end(); ++it) {
    if (it->key != window.key) {
      above.Add(DeviceBox(FrameOf(it->content), screen_.scale));
    }
  }
  return above;
}

void DisplayModel::OnAppGone(WorkerState &state) {
  const WorkerId id = state.Id();
  state.MarkAppGone();
  for (const WindowKey &key : KeysOf(id)) {
    Window *window = stack_.Find(key);
    window->unresponsive = true;
    session_.DamageUnits(FrameOf(window->content));
    MarkRecord();
  }
  if (!HoldsWindowOf(id)) {
    EndWorker(id);
  }
}

std::vector<WindowKey> DisplayModel::KeysOf(WorkerId id) const {
  std::vector<WindowKey> keys;
  for (const Window &window : stack_.BottomToTop()) {
    if (window.worker == id) {
      keys.push_back(window.key);
    }
  }
  return keys;
}

std::vector<WindowKey> DisplayModel::KeysOfApp(AppId app) const {
  std::vector<WindowKey> keys;
  for (const Window &window : stack_.BottomToTop()) {
    if (window.key.app == app) {
      keys.push_back(window.key);
    }
  }
  return keys;
}

void DisplayModel::RemoveWindow(const WindowKey &key) {
  const Window *window = stack_.Find(key);
  if (window == nullptr) {
    return;
  }
  router_.Forget(key);
  session_.DamageUnits(FrameOf(window->content));
  stack_.Remove(key);
  closing_.erase(key);
  restarting_.erase(key);
  apps_.Recreated(key.app, key.id);
  UpdateCursor();
  MarkRecord();
}

void DisplayModel::ShowPending(Window &window) {
  WorkerState *state = workers_.Find(window.worker);
  if (state == nullptr) {
    return;
  }
  auto shown = state->TakePending(window.key.id);
  if (!shown) {
    return;
  }
  std::unique_ptr<PixelLease> previous = std::move(window.shown);
  const std::uint32_t previous_buffer = window.buffer;
  // A buffer of a worker that is gone is dropped, as its id may be one the
  // new worker uses.
  const bool previous_is_ours = window.shown_worker == window.worker;
  window.shown = std::move(shown->lease);
  window.buffer = shown->buffer;
  window.shown_worker = window.worker;
  if (previous && previous_is_ours) {
    state->Returned(previous_buffer, std::move(previous));
    SendTo(window.worker, worker::Release{previous_buffer});
  }
}

void DisplayModel::OnInput(const InputEvent &event, Millis now) {
  now_ = now;
  PointF device = session_.PointerPosition();
  if (const auto *motion = std::get_if<PointerMotion>(&event)) {
    device = session_.MovePointer(*motion);
  } else if (const auto *absolute = std::get_if<PointerAbsolute>(&event)) {
    device = session_.MovePointer(*absolute);
  }
  // The pointer is in device pixels; the windows and the router are in logical
  // units.
  const PointF position{device.x / screen_.scale, device.y / screen_.scale};
  session_.SetCardUnderPointer(!stack_.At(position).has_value());
  for (const Routed &routed : router_.Route(event, position, stack_)) {
    OnRouted(routed);
  }
  session_.SetCardUnderPointer(!stack_.At(position).has_value());
  TrackKeyRepeat(event, now);
  UpdateCursor();
  MarkRecord();
}

// A key press ends the repeat of the key before it and starts its own if the
// keymap repeats it and a window has the keyboard; a release ends its own.
void DisplayModel::TrackKeyRepeat(const InputEvent &event, Millis now) {
  if (const auto *press = std::get_if<KeyPress>(&event)) {
    repeating_ = stack_.Focused();
    key_repeat_.Press(press->keycode, press->repeats && repeating_.has_value(),
                      *press, now);
  } else if (const auto *release = std::get_if<KeyRelease>(&event)) {
    key_repeat_.Release(release->keycode);
  }
}

// Sends the key that repeats again, to the window that had the keyboard when
// it was pressed, if that window still has it.
void DisplayModel::RepeatKey(Millis now) {
  const auto repeat = key_repeat_.OnTime(now);
  if (!repeat) {
    return;
  }
  const Window *window = stack_.Focused() == repeating_ && repeating_
                             ? stack_.Find(*repeating_)
                             : nullptr;
  if (window == nullptr) {
    key_repeat_.FocusLost();
    return;
  }
  SendTo(window->worker,
         worker::Key{window->key.id, repeat->keysym, repeat->text, true, true});
}

void DisplayModel::OnRouted(const Routed &routed) {
  std::visit(
      Overloaded{
          [this](const ToCard &card) {
            // A motion was applied to the session before it was routed.
            if (!std::holds_alternative<PointerMotion>(card.event) &&
                !std::holds_alternative<PointerAbsolute>(card.event) &&
                session_.Handle(card.event)) {
              SendVariant();
            }
          },
          [this](const ToWorker &to) {
            const Window *window = stack_.Find(to.window);
            if (window == nullptr) {
              return;
            }
            if (std::holds_alternative<worker::Close>(to.message)) {
              CloseWindow(to.window, now_);
              return;
            }
            std::visit(
                [&](const auto &message) { SendTo(window->worker, message); },
                to.message);
          },
          [this](const Redraw &redraw) { session_.DamageUnits(redraw.area); },
          [this](const WindowResized &resized) { SendResize(resized.window); },
          [this](const Dismissed &) {
            static_cast<void>(SendToDesktop(DesktopDismiss{}));
          },
      },
      routed);
}

worker::ThemeVariant DisplayModel::CurrentVariant() const {
  return session_.State().variant == Variant::kDark
             ? worker::ThemeVariant::kDark
             : worker::ThemeVariant::kLight;
}

void DisplayModel::SendVariant() {
  const worker::ThemeVariant variant = CurrentVariant();
  for (const WorkerState &state : workers_.All()) {
    if (state.Pid() != 0) {
      SendTo(state.Id(), worker::Variant{variant});
    }
  }
}

void DisplayModel::SetUnresponsive(WorkerId id, bool unresponsive) {
  WorkerState *state = workers_.Find(id);
  if (state == nullptr || state->Unresponsive() == unresponsive) {
    return;
  }
  state->SetUnresponsive(unresponsive);
  // A window of a worker whose app is gone stays marked until it is removed.
  if (!unresponsive && state->AppGone()) {
    return;
  }
  for (const WindowKey &key : KeysOf(id)) {
    // A window re-created after a crash stays marked until its first `frame`.
    if (!unresponsive && restarting_.contains(key)) {
      continue;
    }
    Window *window = stack_.Find(key);
    window->unresponsive = unresponsive;
    session_.DamageUnits(FrameOf(window->content));
  }
  MarkRecord();
}

void DisplayModel::CheckWatchdog(WorkerState &state) {
  const auto deadline = state.Clock().Deadline();
  if (!deadline || state.Killing() != Kill::kNone || now_ < *deadline) {
    return;
  }
  if (!state.Unresponsive()) {
    SetUnresponsive(state.Id(), true);
    output_->Print(WorkerNotRespondingMessage(state.Pid()));
  }
  if (now_ >= *deadline + kKillWait) {
    output_->Print(WorkerMissedDeadlinesMessage(state.Pid()));
    KillWorker(state.Id(), Kill::kCrash);
  }
}

// The worker says its app is, or is no longer, not responding (R48): a flag of
// its own, apart from the sync watchdog's, which the title bar of each of its
// windows shows and the record states.
void DisplayModel::SetNotResponding(WorkerState &state, bool marked) {
  if (state.NotResponding() == marked) {
    return;
  }
  state.SetNotResponding(marked);
  output_->Print(marked ? AppNotRespondingMessage(state.Pid())
                        : AppRespondingMessage(state.Pid()));
  for (const WindowKey &key : KeysOf(state.Id())) {
    session_.DamageUnits(FrameGeometry(stack_.Find(key)->content).title_bar);
  }
  MarkRecord();
}

void DisplayModel::MarkRecord() {
  const std::string text =
      WindowRecord::Text(stack_, PidOf(), screen_.scale, NotRespondingOf());
  if (text != record_text_) {
    record_text_ = text;
    record_.Changed();
  }
}

void DisplayModel::CloseWindow(const WindowKey &key, Millis now) {
  now_ = now;
  const Window *window = stack_.Find(key);
  if (window == nullptr) {
    return;
  }
  // Each click sends `close`; the 3 seconds run from the first.
  SendTo(window->worker, worker::Close{key.id});
  closing_.emplace(key, now + kCloseWait);
}

void DisplayModel::OnTime(Millis now) {
  now_ = now;
  if (const auto entry = startup_.Next(now)) {
    RunStartupEntry(*entry);
  }
  RepeatKey(now);
  RetryResizes();
  RemoveUnansweredCloses(now);
  for (const AppTable::Expired &lapsed : apps_.TakeExpired(now)) {
    RemoveWindow(WindowKey{lapsed.app, lapsed.window});
  }
  for (WorkerState &state : workers_.All()) {
    CheckWatchdog(state);
  }
  if (const auto due = record_.NextWrite(now); due && *due <= now) {
    const bool written = output_->WriteRecord(
        WindowRecord::Text(stack_, PidOf(), screen_.scale, NotRespondingOf()));
    record_.Attempted(now, written);
  }
  sessions_.OnTime(now);
  AnswerFailedStarts(now);
}

// One node of the startup file (R20, desktop Startup file).
void DisplayModel::RunStartupEntry(const StartupQueue::Due &due) {
  const StartupEntry &entry = due.entry;
  switch (entry.kind) {
    case StartupEntry::Kind::kDesktop:
      sessions_.StartDesktop(now_);
      break;
    case StartupEntry::Kind::kTestClient:
      if (const auto started = output_->StartTestClient(due.index, entry.text);
          !started) {
        output_->Print(CannotStartTestClientMessage(
            entry.text, output_->Reason(started.error())));
      }
      break;
    case StartupEntry::Kind::kApp:
      if (const auto index = sessions_.Apps().Apps().IndexOf(entry.text)) {
        static_cast<void>(sessions_.Activate(*index, now_));
      } else {
        output_->Print(UnknownStartupAppMessage(startup_file_, entry.text));
      }
      break;
  }
  AnswerFailedStarts(now_);
}

void DisplayModel::AnswerFailedStarts(Millis now) {
  while (!failed_starts_.empty()) {
    const FailedStart failed = failed_starts_.back();
    failed_starts_.pop_back();
    const AppSessions::Reply reply = std::unexpected(failed.error);
    if (failed.app) {
      sessions_.OnBundleReply(*failed.app, reply, now);
    } else {
      sessions_.OnDesktopReply(reply, now);
    }
  }
}

// Removes the windows whose worker had its time to close them, and ends a
// worker with no window left.
void DisplayModel::RemoveUnansweredCloses(Millis now) {
  std::vector<WindowKey> expired;
  for (const auto &[key, deadline] : closing_) {
    if (deadline <= now) {
      expired.push_back(key);
    }
  }
  for (const WindowKey &key : expired) {
    const Window *window = stack_.Find(key);
    if (window == nullptr) {
      continue;
    }
    const WorkerId id = window->worker;
    if (WorkerState *state = workers_.Find(id)) {
      ReleaseHeld(id, state->RemoveWindow(key.id));
    }
    RemoveWindow(key);
    EndIfEmpty(key.app);
  }
}

// A window's worker; a window whose worker has ended is still shown by the
// app's new worker, once it has one.
const WorkerState *DisplayModel::WorkerOf(const Window &window) const {
  const WorkerState *state = workers_.Find(window.worker);
  if (state == nullptr) {
    const AppState *app = apps_.Find(window.key.app);
    state =
        app != nullptr && app->worker ? workers_.Find(*app->worker) : nullptr;
  }
  return state;
}

// A window's worker's pid, 0 while it has none.
WindowRecord::PidOf DisplayModel::PidOf() const {
  return [this](const Window &window) -> std::int32_t {
    const WorkerState *state = WorkerOf(window);
    return state == nullptr ? 0 : state->Pid();
  };
}

// Whether a window's worker says its app is not responding (R48).
WindowPredicate DisplayModel::NotRespondingOf() const {
  return [this](const Window &window) {
    const WorkerState *state = WorkerOf(window);
    return state != nullptr && state->NotResponding();
  };
}

bool DisplayModel::WantsFrame() const { return session_.WantsFrame(); }

Frame DisplayModel::BuildFrame(std::size_t buffer) {
  for (const Window &window : stack_.BottomToTop()) {
    const WorkerState *state = workers_.Find(window.worker);
    if (state != nullptr && state->HasPending(window.key.id)) {
      ShowPending(*stack_.Find(window.key));
    }
  }
  return session_.BuildFrame(buffer, stack_, router_.CloseHovered(),
                             NotRespondingOf());
}

void DisplayModel::FrameShown(std::size_t buffer) {
  session_.FrameShown(buffer);
}

std::optional<DisplayModel::Millis> DisplayModel::NextDeadline() const {
  std::optional<Millis> earliest = record_.NextWrite(now_);
  const auto consider = [&earliest](const std::optional<Millis> &time) {
    if (time && (!earliest || *time < *earliest)) {
      earliest = time;
    }
  };
  for (const auto &entry : closing_) {
    consider(entry.second);
  }
  consider(startup_.NextDeadline());
  consider(sessions_.NextDeadline());
  consider(key_repeat_.Deadline());
  consider(apps_.NextDeadline());
  for (const WorkerState &state : workers_.All()) {
    consider(KillDeadline(state));
    if (state.Killing() == Kill::kNone) {
      consider(state.ResizeDeadline());
    }
  }
  return earliest;
}

// When a worker that has not answered in time is to be killed, as long as no
// kill is under way.
std::optional<DisplayModel::Millis> DisplayModel::KillDeadline(
    const WorkerState &state) {
  const auto deadline = state.Clock().Deadline();
  if (!deadline || state.Killing() != Kill::kNone) {
    return std::nullopt;
  }
  return state.Unresponsive() ? *deadline + kKillWait : *deadline;
}

// What AppSessions reads (desktop R13 to R21).
WindowSnapshot DisplayModel::Snapshot() const {
  WindowSnapshot snapshot;
  snapshot.apps.resize(sessions_.Apps().Size());
  for (std::size_t app = 0; app < snapshot.apps.size(); ++app) {
    snapshot.apps[app].connected = apps_.FoundApp(app).has_value();
  }
  return snapshot;
}

bool DisplayModel::AtAppLimit() const {
  return apps_.Size() - (apps_.Desktop() ? 1 : 0) >= AppTable::kMaxApps;
}

bool DisplayModel::DesktopHeld() const { return apps_.Desktop().has_value(); }

bool DisplayModel::DesktopReady() const {
  const auto app = apps_.Desktop();
  const AppState *held = app ? apps_.Find(*app) : nullptr;
  const WorkerState *state =
      held != nullptr && held->worker ? workers_.Find(*held->worker) : nullptr;
  return state != nullptr && state->Pid() != 0 &&
         state->Killing() == Kill::kNone;
}

// What AppSessions asks of the core. A start's own failure is answered once
// the action has returned.
void DisplayModel::StartBundle(std::size_t app, const FoundApp &found) {
  const auto connection = apps_.Add(0, Connection::kFoundApp, app);
  if (!connection) {
    failed_starts_.push_back({app, EMFILE});
    return;
  }
  if (const auto started = output_->StartBundle(*connection, app, found);
      !started) {
    apps_.Remove(*connection);
    failed_starts_.push_back({app, started.error()});
    return;
  }
  StartWorkerFor(*connection);
}

void DisplayModel::StartDesktop() {
  const auto connection = apps_.Add(0, Connection::kDesktop);
  if (!connection) {
    failed_starts_.push_back({std::nullopt, EMFILE});
    return;
  }
  if (const auto started = output_->StartDesktop(*connection); !started) {
    apps_.Remove(*connection);
    failed_starts_.push_back({std::nullopt, started.error()});
    return;
  }
  StartWorkerFor(*connection);
}

void DisplayModel::Signal(std::int32_t pid, std::int32_t signal) {
  output_->Request(SignalsApp{},
                   processes::Signal{pid, static_cast<std::uint8_t>(signal)});
}

void DisplayModel::EndFoundApp(std::size_t app) {
  if (const auto connection = apps_.FoundApp(app)) {
    EndApp(*connection);
  }
}

// Desktop R33: the desktop's windows go at once and its worker ends.
void DisplayModel::EndDesktopConnection() {
  const auto app = apps_.Desktop();
  if (!app) {
    return;
  }
  const AppState *state = apps_.Find(*app);
  if (state != nullptr && state->worker) {
    EndWorker(*state->worker);
  }
  ForgetApp(*app);
}

void DisplayModel::Print(const std::string &line) { output_->Print(line); }

bool DisplayModel::WriteAppsRecord(const std::string &text) {
  return output_->WriteAppsRecord(text);
}

std::string DisplayModel::Reason(int error) const {
  return output_->Reason(error);
}

// The actions that wait for the focus and message changes of the later
// entries of the rebuild plan (24 and 26).
bool DisplayModel::SendToApp(std::size_t /*app*/,
                             const scene::KeptMessage & /*message*/) {
  return false;
}

bool DisplayModel::SendToDesktop(const DesktopMessage & /*message*/) {
  return false;
}

void DisplayModel::RaiseAndFocus(const std::vector<WindowKey> & /*keys*/) {}

void DisplayModel::FocusWindow(const std::optional<WindowKey> & /*key*/) {}

void DisplayModel::CloseWindow(const WindowKey & /*key*/) {}

void DisplayModel::ForceEnd(std::size_t /*app*/) {}

void DisplayModel::AppStopped(std::size_t /*app*/) {}

}  // namespace solibre::display
