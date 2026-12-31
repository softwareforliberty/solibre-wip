#include "display_model.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "app_model.h"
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
#include "manifest.h"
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
#include "variant_store.h"
#include "window_record.h"
#include "windows.h"
#include "workers.h"

namespace solibre::display {

namespace {

namespace processes = protocol::processes;
namespace worker = protocol::worker;

constexpr std::uint8_t kSigKill = 9;

// A counted event (steadier-speed-checks R20): a pointer button press or
// release, or a key press, repeat or release. Motion, `enter`, `leave`, wheel,
// focus and close are not.
bool IsCountedEvent(const CoreMessage &message) {
  if (const auto *pointer = std::get_if<worker::Pointer>(&message)) {
    return pointer->kind == worker::PointerKind::kPress ||
           pointer->kind == worker::PointerKind::kRelease;
  }
  return std::holds_alternative<worker::Key>(message);
}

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
    case worker::WindowKind::kPanel:
    case worker::WindowKind::kPopUp:
      break;
  }
  return WindowKind::kNormal;
}

// A content box in logical units, in device pixels.
PixelRect DeviceBox(const PixelRect &units, double scale) {
  return {.x = DevicePixels(units.x, scale),
          .y = DevicePixels(units.y, scale),
          .width = DevicePixels(units.width, scale),
          .height = DevicePixels(units.height, scale)};
}

// The wire's run state for the core's.
worker::RunState WireOf(RunState state) {
  switch (state) {
    case RunState::kStopped:
      return worker::RunState::kStopped;
    case RunState::kPending:
    case RunState::kStarting:
      return worker::RunState::kStarting;
    case RunState::kRunning:
      return worker::RunState::kRunning;
    case RunState::kNotResponding:
      break;
  }
  return worker::RunState::kNotResponding;
}

// The messages the core's own values are on the wire.
CoreMessage WireOf(const DesktopMessage &message) {
  return std::visit(
      Overloaded{
          [](const DesktopFoundApp &found) -> CoreMessage {
            return worker::FoundApp{.app = found.app,
                                    .count = found.count,
                                    .id = found.id,
                                    .name = found.name,
                                    .bundle = found.bundle,
                                    .icon = found.icon};
          },
          [](const DesktopAppState &state) -> CoreMessage {
            return worker::AppState{.app = state.app,
                                    .state = WireOf(state.state),
                                    .windows = state.windows};
          },
          [](const DesktopFocusedApp &focused) -> CoreMessage {
            return worker::FocusedApp{.app = focused.app,
                                      .settings = focused.settings};
          },
          [](const DesktopFocusedMenusEnd & /*end*/) -> CoreMessage {
            return worker::FocusedMenusEnd{};
          },
          [](const DesktopDismiss & /*dismiss*/) -> CoreMessage {
            return worker::Dismiss{};
          },
      },
      message);
}

CoreMessage WireOf(const scene::KeptMessage &message) {
  switch (message.kind) {
    case scene::MessageKind::kQuit:
      return worker::Quit{};
    case scene::MessageKind::kReopen:
      return worker::Reopen{};
    case scene::MessageKind::kSettings:
      return worker::Settings{};
    case scene::MessageKind::kOpen:
      return worker::Open{message.path};
    case scene::MessageKind::kAbout:
      return worker::About{};
    case scene::MessageKind::kPopUpAnswer:
      // The worker's own report to its app, which the core never keeps: a bug.
      std::abort();
    case scene::MessageKind::kPicked:
      break;
  }
  return worker::Picked{message.item};
}

}  // namespace

// Marks one call into the model: the outermost call is one event.
class DisplayModel::EventScope {
 public:
  EventScope(DisplayModel &model, std::optional<WorkerId> from)
      : model_(&model) {
    model_->BeginEvent(from);
  }
  EventScope(const EventScope &) = delete;
  EventScope &operator=(const EventScope &) = delete;
  EventScope(EventScope &&) = delete;
  EventScope &operator=(EventScope &&) = delete;
  ~EventScope() { model_->EndEvent(); }

 private:
  DisplayModel *model_;
};

DisplayModel::DisplayModel(const ScreenGeometry &screen, Theme theme,
                           TextShaper &shaper, PixelMapper &mapper,
                           CoreOutput &output, FrameStats &stats,
                           Variant variant, VariantStore &store)
    : screen_(screen),
      output_(&output),
      stats_(&stats),
      store_(&store),
      mapper_(&mapper),
      session_(screen, std::move(theme), shaper, variant),
      stack_(screen.LogicalWidth(), screen.LogicalHeight(), screen.scale),
      sessions_(*this, *this) {}

std::optional<AppId> DisplayModel::OnAppConnection(std::int32_t peer_pid) {
  return apps_.Add(peer_pid);
}

void DisplayModel::OnAppAdopted(AppId app, Millis now) {
  const EventScope event(*this, std::nullopt);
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
    return desktop_bundle_;
  }
  if (state->kind == Connection::kFoundApp) {
    return sessions_.Apps().Apps().At(state->index).path;
  }
  return "";
}

// Whether an `open` waits for the found app's start (text-editor R14).
// The About values of the found app's manifest (toolkit-parts R31); empty for
// any other connection.
worker::AboutValues DisplayModel::AboutOf(AppId app) const {
  const AppState *state = apps_.Find(app);
  if (state == nullptr || state->kind != Connection::kFoundApp) {
    return {};
  }
  const FoundApp &found = sessions_.Apps().Apps().At(state->index);
  const AboutKeys &keys = found.about;
  return {.name = found.name,
          .id = found.id,
          .icon = found.icon,
          .version = keys.version,
          .build = keys.build,
          .developer = keys.developer,
          .summary = keys.summary,
          .copyright = keys.copyright,
          .website = keys.website,
          .support = keys.support,
          .issues = keys.issues,
          .license = keys.license,
          .credits = keys.credits};
}

bool DisplayModel::OpeningOf(AppId app) const {
  const AppState *state = apps_.Find(app);
  return state != nullptr && state->kind == Connection::kFoundApp &&
         sessions_.Opening(state->index);
}

bool DisplayModel::ThemeRightOf(AppId app) const {
  const AppState *state = apps_.Find(app);
  return state != nullptr && state->theme_right;
}

void DisplayModel::StartWorkerFor(AppId app) {
  const bool desktop = apps_.Find(app)->kind == Connection::kDesktop;
  const WorkerId id =
      workers_.Add(app, screen_.scale, desktop, ThemeRightOf(app)).Id();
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
  const EventScope event(*this, std::nullopt);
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
    output_->Request(SignalsWorker{id}, processes::Signal{.pid = state->Pid(),
                                                          .signal = kSigKill});
    return;
  }
  // The opening messages are one send for the sync.
  output_->Send(id, worker::Hello{.min_version = worker::kMinVersion,
                                  .max_version = worker::kMaxVersion});
  output_->Send(id, worker::Start{.session = apps_.NextSession(state->App()),
                                  .desktop = state->Desktop(),
                                  .bundle = BundleOf(state->App()),
                                  .opening = OpeningOf(state->App()),
                                  .theme = state->ThemeRight(),
                                  .about = AboutOf(state->App())});
  output_->Send(id, worker::Screen{.width = screen_.LogicalWidth(),
                                   .height = screen_.LogicalHeight()});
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
    output_->Request(SignalsWorker{id}, processes::Signal{.pid = state->Pid(),
                                                          .signal = kSigKill});
  }
}

// A worker that breaks a rule is condemned once: one line, one kill, and its
// channel is closed, so nothing it sent after is read.
void DisplayModel::OnProtocolError(WorkerId id, const std::string &problem) {
  const EventScope event(*this, id);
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
  const bool ends =
      state != nullptr && (state->kind == Connection::kUnidentified ||
                           state->kind == Connection::kStoppedApp);
  if (ends && state->worker && KeysOfApp(app).empty()) {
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

// R26: the end of the messages read from a worker in one wakeup ends what a
// menu's removal kept for the messages that might follow it.
void DisplayModel::OnBatchEnd(WorkerId /*id*/) {
  const EventScope event(*this, std::nullopt);
}

void DisplayModel::OnChannelClosed(WorkerId id) {
  const EventScope event(*this, id);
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
  const EventScope event(*this, std::nullopt);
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
  const EventScope event(*this, id);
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
          [&](const worker::WindowTitle &titled) { Handle(state, titled); },
          [&](const worker::AppGone &) { OnAppGone(state); },
          [&](const worker::NotResponding &) { SetNotResponding(state, true); },
          [&](const worker::Responding &) { SetNotResponding(state, false); },
          [&](const worker::MenusBegin &) { OnMenusBegin(state); },
          [&](const worker::Menu &menu) { OnMenu(state, menu); },
          [&](const worker::MenusEnd &end) { OnMenusEnd(state, end); },
          [&](const worker::MenuItems &batch) { OnMenuItems(state, batch); },
          [&](const worker::MenuItemsEnd &end) { OnMenuItemsEnd(state, end); },
          [&](const worker::MenusDropped &) {
            // File-tracking R42: the desktop's worker dropped the focused
            // set, which the focused app's worker is asked to send again.
            if (const auto focused = sessions_.FocusedApp()) {
              sessions_.AskAgain(*focused);
            }
          },
          [&](const worker::Settled &settled) { Handle(state, settled); },
          [&](const worker::Activate &activate) {
            Answer(state, sessions_.Activate(activate.app, now_));
          },
          [&](const worker::QuitApp &quit) {
            Answer(state, sessions_.Quit(quit.app));
          },
          [&](const worker::OpenSettings &settings) {
            Answer(state, sessions_.OpenSettings(settings.app));
          },
          [&](const worker::Pick &pick) {
            Answer(state, sessions_.Pick(pick.app, pick.item));
          },
          [&](const worker::RaiseWindow &raise) { Handle(state, raise); },
          [&](const worker::OpenDocument &open) {
            sessions_.OpenDocument(open.path, now_);
          },
          [&](const worker::SetVariant &set) {
            OnSetVariant(state.Id(), set.variant);
          },
          [&](const worker::OpenAbout &about) {
            Answer(state, sessions_.OpenAbout(about.app));
          },
      },
      message);
}

std::optional<std::size_t> DisplayModel::FoundAppOf(
    const WorkerState &state) const {
  const AppState *app = apps_.Find(state.App());
  if (app != nullptr && app->kind == Connection::kFoundApp) {
    return app->index;
  }
  return std::nullopt;
}

// Desktop R22, file-tracking R42: a set the focused app sends goes on to the
// desktop's worker as it comes, beginning with the focused app and whether it
// handles Settings. Only a found app's set counts: no other connection has a
// tile or an app menu.
void DisplayModel::OnMenusBegin(WorkerState &state) {
  state.OnMenusBegin();
  state.SetPassing(false);
  const auto app = FoundAppOf(state);
  if (!app) {
    return;
  }
  sessions_.OnMenusBegin(*app);
  state.SetPassing(sessions_.FocusedApp() == app);
  PassOn(state, worker::FocusedApp{.app = static_cast<std::int32_t>(*app),
                                   .settings = sessions_.Settings(*app)});
}

void DisplayModel::OnMenu(WorkerState &state, const worker::Menu &menu) {
  state.OnMenu(menu);
  PassOn(state,
         worker::FocusedMenu{
             .menu = menu.menu, .title = menu.title, .count = menu.count});
}

void DisplayModel::OnMenuItems(WorkerState &state,
                               const worker::MenuItems &batch) {
  if (const auto problem = state.OnMenuItems(batch)) {
    OnProtocolError(state.Id(), *problem);
    return;
  }
  if (const auto app = FoundAppOf(state)) {
    sessions_.OnMenuItems(*app, ItemsOf(batch.items));
  }
  PassOn(state, worker::FocusedMenuItems{.target = batch.target,
                                         .list = batch.list,
                                         .count = batch.count,
                                         .items = batch.items});
}

void DisplayModel::OnMenuItemsEnd(WorkerState &state,
                                  const worker::MenuItemsEnd &end) {
  if (const auto problem = state.OnMenuItemsEnd(end)) {
    OnProtocolError(state.Id(), *problem);
    return;
  }
  PassOn(state,
         worker::FocusedMenuItemsEnd{.target = end.target, .list = end.list});
}

// The set ends. When it changes whether the app handles Settings, the desktop
// has been told the old flag: the set is not ended there, and comes again.
void DisplayModel::OnMenusEnd(WorkerState &state, const worker::MenusEnd &end) {
  state.OnMenusEnd();
  const auto app = FoundAppOf(state);
  if (!app) {
    return;
  }
  if (!sessions_.OnMenusEnd(*app, end.settings)) {
    PassOn(state, worker::FocusedMenusEnd{});
  }
  state.SetPassing(false);
}

// Sends the desktop's worker the next message of the set being passed. The
// set stops passing when the focus moved off its app, or when the desktop's
// worker takes no message: the app is then asked for its menus again.
void DisplayModel::PassOn(WorkerState &state, const CoreMessage &message) {
  if (!state.Passing()) {
    return;
  }
  const auto app = FoundAppOf(state);
  if (!app || sessions_.FocusedApp() != app) {
    state.SetPassing(false);
    return;
  }
  const auto desktop = ReadyWorker(apps_.Desktop());
  if (!desktop || !SendTo(*desktop, message)) {
    state.SetPassing(false);
    sessions_.AskAgain(*app);
  }
}

// Desktop R34: a request that names an app past the found apps is a protocol
// error of the desktop's.
void DisplayModel::Answer(const WorkerState &state,
                          const AppSessions::Problem &problem) {
  if (problem) {
    OnProtocolError(state.Id(), *problem);
  }
}

// Desktop R39: the desktop raises one of its own normal windows, which is then
// focused as R15 says; one the core removed is no longer there to raise.
void DisplayModel::Handle(const WorkerState &state,
                          const worker::RaiseWindow &raise) {
  const WindowKey key{.app = state.App(), .id = raise.window};
  if (stack_.Find(key) != nullptr) {
    RaiseAndFocus({key});
  }
}

void DisplayModel::Handle(WorkerState &state, const worker::Window &opened) {
  const WindowKey key{.app = state.App(), .id = opened.window};
  if (Window *existing = stack_.Find(key)) {
    Recreate(state, *existing, opened);
    return;
  }
  const std::optional<WindowKey> before = stack_.Focused();
  switch (opened.kind) {
    case worker::WindowKind::kPopUp:
      ShowPopUp(state, key, opened, before);
      return;
    case worker::WindowKind::kNormal:
    case worker::WindowKind::kPanel:
      ShowAppWindow(state, key, opened, before);
      return;
    case worker::WindowKind::kBar:
    case worker::WindowKind::kDock:
    case worker::WindowKind::kMenu:
      break;
  }
  ShowDesktopWindow(state, key, opened, before);
}

// R12: the window an `owner` names is one of the app's shown normal windows;
// else a protocol error, and false.
bool DisplayModel::OwnerIsValid(const WorkerState &state, const WindowKey &key,
                                const worker::Window &opened) {
  if (opened.owner == 0 ||
      stack_.CanOwn(WindowKey{.app = state.App(), .id = opened.owner}, key)) {
    return true;
  }
  OnProtocolError(state.Id(), "window " + std::to_string(opened.window) +
                                  " has owner " + std::to_string(opened.owner) +
                                  ", which is not one of its shown windows");
  return false;
}

// A normal window, or a panel window (R11), of an app: placed above the
// others of its layer, and given focus unless it is hidden.
void DisplayModel::ShowAppWindow(WorkerState &state, const WindowKey &key,
                                 const worker::Window &opened,
                                 const std::optional<WindowKey> &before) {
  if (!OwnerIsValid(state, key, opened)) {
    return;
  }
  std::optional<WindowKey> owner;
  if (opened.owner != 0) {
    owner = WindowKey{.app = state.App(), .id = opened.owner};
  }
  const bool menu_shown = stack_.MenuShown();
  const WindowKind kind = opened.kind == worker::WindowKind::kPanel
                              ? WindowKind::kPanel
                              : WindowKind::kNormal;
  Window *window = stack_.Place(key, opened.title, opened.width, opened.height,
                                std::nullopt, kind, owner);
  if (window == nullptr) {
    return;
  }
  window->buttons = TitleBarButtons::FromBits(opened.buttons);
  window->worker = state.Id();
  window->min_width = opened.min_width;
  window->min_height = opened.min_height;
  window->resizable = opened.resizable;
  startup_.FirstWindowShown();
  state.OnWindow(opened);
  if (const AppState *app = apps_.Find(state.App());
      app != nullptr && app->kind == Connection::kFoundApp) {
    sessions_.OnWindowShown(app->index);
  }
  MarkRecord();
  if (window->hidden) {
    // A panel window of an app that isn't focused is placed and not drawn,
    // and the focus stays where it was (R11).
    return;
  }
  session_.DamageUnits(FrameOf(window->content));
  if (menu_shown) {
    // The menu closes first (R26), and focus goes to this window after it.
    CloseMenus();
    return;
  }
  GiveFocusTo(state.Id(), opened.window, before);
}

// R26: closes the menu that is open, an app's pop-up or the desktop's.
void DisplayModel::CloseMenus() {
  if (const auto pop_up = stack_.PopUp()) {
    ClosePopUp(*pop_up);
  } else {
    static_cast<void>(SendToDesktop(DesktopDismiss{}));
  }
}

// ADR 0040: a submenu is a menu window owned by a menu window; else a
// protocol error, and false.
bool DisplayModel::MenuOwnerIsValid(const WorkerState &state,
                                    const worker::Window &opened) {
  if (opened.kind != worker::WindowKind::kMenu || opened.owner == 0) {
    return true;
  }
  const Window *owner =
      stack_.Find(WindowKey{.app = state.App(), .id = opened.owner});
  if (owner != nullptr && owner->kind == WindowKind::kMenu) {
    return true;
  }
  OnProtocolError(state.Id(), "window " + std::to_string(opened.window) +
                                  " has owner " + std::to_string(opened.owner) +
                                  ", which is not a menu window");
  return false;
}

// A window that is new has the keyboard focus, which `before` had.
void DisplayModel::GiveFocusTo(WorkerId worker, std::uint32_t window,
                               const std::optional<WindowKey> &before) {
  TakeFocusFrom(before);
  SendTo(worker, worker::Focus{.window = window, .focused = true});
}

void DisplayModel::TakeFocusFrom(const std::optional<WindowKey> &before) {
  if (const Window *lost = before ? stack_.Find(*before) : nullptr) {
    session_.DamageUnits(FrameOfWindow(*lost));
    SendTo(lost->worker,
           worker::Focus{.window = lost->key.id, .focused = false});
  }
}

// Desktop R35: a window of the desktop is placed where it says, above the
// others and not focused, but for a `menu`, which takes keyboard focus while
// the stack remembers the window that had it (R26).
void DisplayModel::ShowDesktopWindow(WorkerState &state, const WindowKey &key,
                                     const worker::Window &opened,
                                     const std::optional<WindowKey> &before) {
  const PixelRect place{.x = opened.x,
                        .y = opened.y,
                        .width = opened.width,
                        .height = opened.height};
  if (!MenuOwnerIsValid(state, opened)) {
    return;
  }
  // A menu shown in the sync that removed the shown one takes over the window
  // focus was to return to, so that window sees no focus in between (R26).
  std::optional<WindowKey> takes_over;
  if (opened.kind == worker::WindowKind::kMenu && pending_ && pending_->menu &&
      pending_->worker == state.Id()) {
    takes_over = pending_->returned;
    pending_.reset();
  }
  Window *window = stack_.PlaceDesktop(key, KindOf(opened.kind), opened.title,
                                       place, takes_over);
  if (window == nullptr) {
    return;
  }
  window->worker = state.Id();
  if (opened.owner != 0) {
    window->owner = WindowKey{.app = state.App(), .id = opened.owner};
  }
  startup_.FirstWindowShown();
  state.OnWindow(opened);
  session_.DamageUnits(window->content);
  if (opened.kind != worker::WindowKind::kMenu) {
    return;
  }
  GiveFocusTo(state.Id(), opened.window, before);
}

void DisplayModel::ShowPopUp(WorkerState &state, const WindowKey &key,
                             const worker::Window &opened,
                             const std::optional<WindowKey> &before) {
  const WindowKey owner{.app = state.App(), .id = opened.owner};
  // The worker gives the place from its owner's content, which it can't see on
  // the screen; the stack keeps it on the screen (R24).
  const Window *owner_window = stack_.Find(owner);
  const PixelRect origin =
      owner_window != nullptr ? owner_window->content : PixelRect{};
  const PixelRect place{.x = origin.x + opened.x,
                        .y = origin.y + opened.y,
                        .width = opened.width,
                        .height = opened.height};
  const PopUpPlaced placed = stack_.PlacePopUp(key, owner, place);
  if (placed.outcome == PopUpPlace::kProtocolError) {
    OnProtocolError(state.Id(),
                    "pop-up " + std::to_string(opened.window) +
                        " is not one for the app's focused window, or is a "
                        "second, or is of a size past the most");
    return;
  }
  state.OnWindow(opened);
  if (placed.outcome == PopUpPlace::kClosed) {
    // The owner lost the focus after the worker looked: close it, no fault.
    SendTo(state.Id(), worker::Close{opened.window});
    return;
  }
  Window &window = *placed.window;
  window.worker = state.Id();
  startup_.FirstWindowShown();
  session_.DamageUnits(window.content);
  GiveFocusTo(state.Id(), opened.window, before);
}

// `key` is a copy: it may name the stack's own entry, which the erase moves.
void DisplayModel::ClosePopUp(WindowKey key) {
  const Window *window = stack_.Find(key);
  if (window == nullptr || window->kind != WindowKind::kPopUp) {
    return;
  }
  const WorkerId worker = window->worker;
  EraseWindow(key);
  SendTo(worker, worker::Close{key.id});
}

void DisplayModel::Handle(WorkerState &state, const worker::Cursor &cursor) {
  if (Window *window =
          stack_.Find(WindowKey{.app = state.App(), .id = cursor.window})) {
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
  const PointF position{.x = device.x / screen_.scale,
                        .y = device.y / screen_.scale};
  const std::optional<Hit> hit = stack_.At(position);
  const Window *window = hit ? stack_.Find(hit->window) : nullptr;
  session_.SetCursorShape(InputRouter::CursorFor(
      hit, window == nullptr ? worker::CursorShape::kArrow : window->cursor));
}

// Desktop R54: the window's title bar shows the new title, and the record
// states it. A window the core has already removed is not in the stack.
void DisplayModel::Handle(WorkerState &state,
                          const worker::WindowTitle &titled) {
  const WindowKey key{.app = state.App(), .id = titled.window};
  if (stack_.SetTitle(key, titled.title)) {
    session_.DamageUnits(FrameGeometry(stack_.Find(key)->content).title_bar);
    MarkRecord();
  }
}

// The worker handled everything sent before its oldest `settle`: each window
// it had then shows one more settle (steadier-speed-checks R19). `Check`
// already refused a `settled` with none outstanding.
void DisplayModel::Handle(WorkerState &state,
                          const worker::Settled & /*settled*/) {
  for (const std::uint32_t id : state.OnSettled()) {
    if (Window *window = stack_.Find(WindowKey{.app = state.App(), .id = id})) {
      ++window->settled_count;
    }
  }
  MarkRecord();
}

void DisplayModel::Handle(WorkerState &state, const worker::Resized &resized) {
  state.OnResized(resized);
  SendResize(WindowKey{.app = state.App(), .id = resized.window});
}

void DisplayModel::SendResize(const WindowKey &key) {
  const Window *window = stack_.Find(key);
  WorkerState *state =
      window == nullptr ? nullptr : workers_.Find(window->worker);
  if (state == nullptr || state->Killing() != Kill::kNone) {
    return;
  }
  const auto size =
      state->NextResize(key.id,
                        WindowSize{.width = window->content.width,
                                   .height = window->content.height},
                        now_);
  if (!size) {
    return;
  }
  const bool taken =
      SendTo(state->Id(), worker::Resize{.window = key.id,
                                         .width = size->width,
                                         .height = size->height});
  state->ResizeSent(key.id, *size, taken, now_);
}

void DisplayModel::RetryResizes() {
  for (const WorkerState &state : workers_.All()) {
    if (state.Killing() != Kill::kNone) {
      continue;
    }
    for (const std::uint32_t window : state.ResizesDue(now_)) {
      SendResize(WindowKey{.app = state.App(), .id = window});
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
    SendTo(state.Id(), worker::Focus{.window = opened.window, .focused = true});
  }
  // The window keeps the size the core shows, and its new worker is told to
  // make it at that size when it made it at another (R47).
  SendResize(window.key);
  MarkRecord();
}

void DisplayModel::Handle(WorkerState &state, const worker::WindowGone &gone) {
  const WorkerId id = state.Id();
  state.OnWindowGone(gone.window);
  RemoveWindow(WindowKey{.app = state.App(), .id = gone.window});
  if (state.AppGone() && !HoldsWindowOf(id)) {
    EndWorker(id);
    return;
  }
  // R18: a stopped app's connection ends with its last window.
  if (const AppState *app = apps_.Find(state.App());
      app != nullptr && app->kind == Connection::kStoppedApp) {
    EndIfEmpty(state.App());
  }
}

void DisplayModel::Handle(WorkerState &state, worker::Buffer &buffer) {
  auto lease =
      mapper_->Map(std::move(buffer.pixels),
                   PixelSize{.width = static_cast<int>(buffer.width),
                             .height = static_cast<int>(buffer.height),
                             .stride = static_cast<int>(buffer.stride)});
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
    damage.Add(PixelRect{
        .x = rect.x, .y = rect.y, .width = rect.width, .height = rect.height});
  }
  const bool full = damage.Area() * 2 > state.BufferPixels(frame.buffer);
  stats_->RecordWorker(full, frame.draw_time);
}

void DisplayModel::Handle(WorkerState &state, const worker::Frame &frame) {
  Window *window =
      stack_.Find(WindowKey{.app = state.App(), .id = frame.window});
  if (window == nullptr) {
    return;
  }
  RecordWorkerFrame(state, frame);
  if (const auto replaced = state.OnFrame(frame)) {
    SendTo(state.Id(), worker::Release{*replaced});
  }
  ClearRestartMark(state, *window);
  const PixelRect box = DeviceBox(window->content, screen_.scale);
  const PixelRect screen{
      .x = 0, .y = 0, .width = screen_.width, .height = screen_.height};
  const Region above = CoveredAbove(*window);
  bool on_screen = false;
  for (const worker::Rect &rect : frame.damage) {
    const PixelRect cut = Intersect(PixelRect{.x = box.x + rect.x,
                                              .y = box.y + rect.y,
                                              .width = rect.width,
                                              .height = rect.height},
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
  if (stack_.Find(key) == nullptr) {
    return;
  }
  // R26: a pop-up goes with its owner.
  const auto pop_up = stack_.PopUp();
  const Window *pop_up_window = pop_up ? stack_.Find(*pop_up) : nullptr;
  if (pop_up_window != nullptr && pop_up_window->owner == key) {
    ClosePopUp(pop_up_window->key);
  }
  EraseWindow(key);
}

// Takes the window out of the stack and out of what the model keeps for it.
void DisplayModel::EraseWindow(const WindowKey &key) {
  const Window *window = stack_.Find(key);
  if (window == nullptr) {
    return;
  }
  router_.Forget(key);
  session_.DamageUnits(FrameOf(window->content));
  const bool focused = stack_.Focused() == key;
  const WorkerId worker = window->worker;
  if (const auto closed = stack_.Remove(key)) {
    pending_ = PendingFocus{
        .menu = true, .worker = worker, .returned = closed->returned};
  } else if (const auto back = stack_.Focused(); focused && back) {
    // A submenu that closes while its menu window stays gives it the focus.
    if (const Window *owner = stack_.Find(*back)) {
      SendTo(owner->worker,
             worker::Focus{.window = owner->key.id, .focused = true});
    }
  } else if (focused) {
    pending_ =
        PendingFocus{.menu = false, .worker = worker, .returned = std::nullopt};
  }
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
  const EventScope scope(*this, std::nullopt);
  now_ = now;
  if (TakenByShortcuts(event, now)) {
    return;
  }
  PointF device = session_.PointerPosition();
  if (const auto *motion = std::get_if<PointerMotion>(&event)) {
    device = session_.MovePointer(*motion);
  } else if (const auto *absolute = std::get_if<PointerAbsolute>(&event)) {
    device = session_.MovePointer(*absolute);
  }
  // The pointer is in device pixels; the windows and the router are in logical
  // units.
  const PointF position{.x = device.x / screen_.scale,
                        .y = device.y / screen_.scale};
  for (const Routed &routed :
       router_.Route(event, position, stack_, sessions_.HeldModifiers())) {
    OnRouted(routed);
  }
  TrackKeyRepeat(event, now);
  UpdateCursor();
  MarkRecord();
}

void DisplayModel::OnSettleRequest(std::span<const InputEvent> events,
                                   Millis now) {
  for (const InputEvent &event : events) {
    OnInput(event, now);
  }
  now_ = now;
  for (WorkerState &state : workers_.All()) {
    if (state.Pid() != 0 && state.WindowCount() > 0 &&
        SendTo(state.Id(), worker::Settle{})) {
      state.SettleSent();
    }
  }
}

// A key the shortcuts take goes no further; a taken press ends the repeat of
// the key before it and starts none, and its repeats and release do nothing.
bool DisplayModel::TakenByShortcuts(const InputEvent &event, Millis now) {
  const bool press = std::holds_alternative<KeyPress>(event);
  if (!press && !std::holds_alternative<KeyRelease>(event)) {
    return false;
  }
  if (!sessions_.OnKey(event, now)) {
    return false;
  }
  if (press) {
    key_repeat_.FocusLost();
  }
  return true;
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
  Window *window = stack_.Focused() == repeating_ && repeating_
                       ? stack_.Find(*repeating_)
                       : nullptr;
  if (window == nullptr) {
    key_repeat_.FocusLost();
    return;
  }
  SendInput(*window, worker::Key{.window = window->key.id,
                                 .keysym = repeat->keysym,
                                 .text = repeat->text,
                                 .pressed = true,
                                 .repeat = true});
}

// Sends the window's worker a message that came from input, and counts it for
// the window when it is a counted event the connection took (R20).
void DisplayModel::SendInput(Window &window, const CoreMessage &message) {
  if (SendTo(window.worker, message) && IsCountedEvent(message)) {
    ++window.input_count;
    MarkRecord();
  }
}

void DisplayModel::OnRouted(const Routed &routed) {
  std::visit(
      Overloaded{
          [this](const ToWorker &to) {
            Window *window = stack_.Find(to.window);
            if (window == nullptr) {
              return;
            }
            if (std::holds_alternative<worker::Close>(to.message)) {
              CloseWindow(to.window, now_);
              return;
            }
            std::visit(
                [&](const auto &message) { SendInput(*window, message); },
                to.message);
          },
          [this](const Redraw &redraw) { session_.DamageUnits(redraw.area); },
          [this](const WindowResized &resized) { SendResize(resized.window); },
          [this](const Dismissed &dismissed) {
            if (dismissed.pop_up) {
              ClosePopUp(*dismissed.pop_up);
              return;
            }
            static_cast<void>(SendToDesktop(DesktopDismiss{}));
          },
      },
      routed);
}

worker::ThemeVariant DisplayModel::CurrentVariant() const {
  return session_.CurrentVariant() == Variant::kDark
             ? worker::ThemeVariant::kDark
             : worker::ThemeVariant::kLight;
}

void DisplayModel::SwitchVariant(Variant variant,
                                 std::optional<WorkerId> requester) {
  if (!session_.SetVariant(variant)) {
    return;
  }
  const worker::ThemeVariant sent = CurrentVariant();
  for (const WorkerState &state : workers_.All()) {
    if (state.Pid() != 0) {
      SendTo(state.Id(), worker::Variant{.variant = sent,
                                         .requested = requester == state.Id()});
    }
  }
}

void DisplayModel::OnSetVariant(WorkerId worker, worker::ThemeVariant variant) {
  const Variant wanted =
      variant == worker::ThemeVariant::kDark ? Variant::kDark : Variant::kLight;
  if (wanted == session_.CurrentVariant()) {
    return;
  }
  SwitchVariant(wanted, worker);
  store_->Store(wanted);
}

void DisplayModel::OnStoredVariant(Variant variant) {
  const EventScope event(*this, std::nullopt);
  SwitchVariant(variant, std::nullopt);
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
  const EventScope event(*this, std::nullopt);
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
  const EventScope event(*this, std::nullopt);
  now_ = now;
  if (const auto entry = startup_.Next(now)) {
    RunStartupEntry(*entry);
  }
  RepeatKey(now);
  RetryResizes();
  RemoveUnansweredCloses(now);
  for (const AppTable::Expired &lapsed : apps_.TakeExpired(now)) {
    RemoveWindow(WindowKey{.app = lapsed.app, .id = lapsed.window});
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
  for (const Window &window : stack_.BottomToTop()) {
    StackEntry entry{.key = window.key,
                     .kind = window.kind,
                     .hidden = window.hidden,
                     .closable = window.buttons.HasClose()};
    if (const AppState *app = apps_.Find(window.key.app)) {
      entry.connection = app->kind;
      entry.app = app->index;
    }
    snapshot.stack.push_back(entry);
  }
  snapshot.focused = stack_.Focused();
  snapshot.menu_shown = stack_.MenuShown();
  snapshot.menu_return = stack_.ReturnWindow();
  snapshot.apps.resize(sessions_.Apps().Size());
  for (std::size_t app = 0; app < snapshot.apps.size(); ++app) {
    const auto connection = apps_.FoundApp(app);
    snapshot.apps[app].connected = connection.has_value();
    const AppState *state = connection ? apps_.Find(*connection) : nullptr;
    const WorkerState *worker = state != nullptr && state->worker
                                    ? workers_.Find(*state->worker)
                                    : nullptr;
    snapshot.apps[app].not_responding =
        worker != nullptr && worker->NotResponding();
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
    failed_starts_.push_back({.app = app, .error = EMFILE});
    return;
  }
  apps_.Find(*connection)->theme_right = found.theme_right;
  if (const auto started = output_->StartBundle(*connection, app, found);
      !started) {
    apps_.Remove(*connection);
    failed_starts_.push_back({.app = app, .error = started.error()});
    return;
  }
  StartWorkerFor(*connection);
}

void DisplayModel::StartDesktop() {
  const auto connection = apps_.Add(0, Connection::kDesktop);
  if (!connection) {
    failed_starts_.push_back({.app = std::nullopt, .error = EMFILE});
    return;
  }
  if (const auto started = output_->StartDesktop(*connection); !started) {
    apps_.Remove(*connection);
    failed_starts_.push_back({.app = std::nullopt, .error = started.error()});
    return;
  }
  StartWorkerFor(*connection);
}

void DisplayModel::Signal(std::int32_t pid, std::int32_t signal) {
  output_->Request(
      SignalsApp{},
      processes::Signal{.pid = pid,
                        .signal = static_cast<std::uint8_t>(signal)});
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
  EndConnection(*app);
}

void DisplayModel::Print(const std::string &line) { output_->Print(line); }

bool DisplayModel::WriteAppsRecord(const std::string &text) {
  return output_->WriteAppsRecord(text);
}

std::string DisplayModel::Reason(int error) const {
  return output_->Reason(error);
}

// R26: an event that moves keyboard focus first closes the menu that is open.
void DisplayModel::FocusWindow(const std::optional<WindowKey> &key) {
  if (stack_.MenuShown()) {
    stack_.Focus(key);
    CloseMenus();
    return;
  }
  const std::optional<WindowKey> before = stack_.Focused();
  if (before == key) {
    return;
  }
  stack_.Focus(key);
  TakeFocusFrom(before);
  if (const Window *gained = key ? stack_.Find(*key) : nullptr) {
    session_.DamageUnits(FrameOfWindow(*gained));
    SendTo(gained->worker,
           worker::Focus{.window = gained->key.id, .focused = true});
  }
}

// R17: the app's windows go above the other normal windows, in order, and
// the topmost of them is focused.
void DisplayModel::RaiseAndFocus(const std::vector<WindowKey> &keys) {
  stack_.RaiseAll(keys);
  std::optional<WindowKey> top;
  for (const Window &window : stack_.BottomToTop()) {
    if (std::ranges::find(keys, window.key) != keys.end()) {
      top = window.key;
      session_.DamageUnits(FrameOfWindow(window));
    }
  }
  FocusWindow(top);
}

void DisplayModel::CloseWindow(const WindowKey &key) { CloseWindow(key, now_); }

// Ends a found app's connection, its worker and its windows at once.
void DisplayModel::EndConnection(AppId app) {
  const AppState *state = apps_.Find(app);
  if (state != nullptr && state->worker) {
    EndWorker(*state->worker);
  }
  ForgetApp(app);
}

void DisplayModel::ForceEnd(std::size_t app) {
  if (const auto connection = apps_.FoundApp(app)) {
    EndConnection(*connection);
  }
}

// R14, R18: the app's connection is a stopped app's while windows remain, else
// it ends now.
void DisplayModel::AppStopped(std::size_t app) {
  const auto connection = apps_.FoundApp(app);
  if (!connection) {
    return;
  }
  if (KeysOfApp(*connection).empty()) {
    EndConnection(*connection);
    return;
  }
  apps_.Find(*connection)->kind = Connection::kStoppedApp;
}

// R72, R26: at the end of the outermost call, the focus a removal left to
// answer is answered once, and `AppSessions` is told the focused window if it
// changed. A menu's removal waits for what its worker sends after it in the
// same batch of messages, which may show the next menu.
void DisplayModel::BeginEvent(std::optional<WorkerId> from) {
  if (depth_++ > 0) {
    return;
  }
  event_from_ = from;
  if (pending_ && !(pending_->menu && from == pending_->worker)) {
    SettleFocus();
  }
}

void DisplayModel::EndEvent() {
  if (--depth_ > 0) {
    return;
  }
  // A focus the event gave after the removal replaces the answer.
  if (pending_ && stack_.Focused()) {
    pending_.reset();
  }
  if (!(pending_ && pending_->menu && event_from_ == pending_->worker)) {
    SettleFocus();
  }
  // What the event changed that the desktop and the apps are to be told.
  sessions_.Pump(now_);
}

void DisplayModel::ResolvePending() {
  const std::optional<PendingFocus> taken =
      std::exchange(pending_, std::nullopt);
  if (!taken) {
    return;
  }
  const PendingFocus &pending = *taken;
  const WindowSnapshot snapshot = Snapshot();
  ++tally_.asked;
  const FocusAnswer answer =
      NextFocus(FocusInput{.event = pending.menu ? FocusEvent::kMenuClosed
                                                 : FocusEvent::kFocusedGone,
                           .stack = snapshot.stack,
                           .window = pending.returned,
                           .focused_app = sessions_.FocusedApp()});
  if (answer.window == FocusChange::kSet) {
    FocusWindow(answer.key);
  }
}

void DisplayModel::SettleFocus() {
  ResolvePending();
  TellFocus();
  if (SyncFocusedApp()) {
    TellFocus();
  }
}

namespace {

// The windows whose `hidden` differs from what `was` says.
std::vector<WindowKey> Changed(
    const WindowStack &stack,
    const std::vector<std::pair<WindowKey, bool>> &was) {
  std::vector<WindowKey> changed;
  for (const auto &[key, hidden] : was) {
    const Window *window = stack.Find(key);
    if (window != nullptr && window->hidden != hidden) {
      changed.push_back(key);
    }
  }
  return changed;
}

}  // namespace

bool DisplayModel::SyncFocusedApp() {
  std::optional<AppId> app;
  if (const auto index = sessions_.FocusedApp()) {
    app = apps_.FoundApp(*index);
  }
  std::vector<std::pair<WindowKey, bool>> was;
  for (const Window &window : stack_.BottomToTop()) {
    was.emplace_back(window.key, window.hidden);
  }
  const std::optional<WindowKey> before = stack_.Focused();
  stack_.SetFocusedApp(app);
  for (const WindowKey &key : Changed(stack_, was)) {
    session_.DamageUnits(FrameOfWindow(*stack_.Find(key)));
    MarkRecord();
  }
  const std::optional<WindowKey> after = stack_.Focused();
  if (before == after) {
    return false;
  }
  // The window that was hidden has no frame to repaint, the one that took
  // the focus has.
  if (const Window *gained = after ? stack_.Find(*after) : nullptr) {
    session_.DamageUnits(FrameOfWindow(*gained));
    GiveFocusTo(gained->worker, gained->key.id, before);
  } else if (const Window *lost = before ? stack_.Find(*before) : nullptr) {
    SendTo(lost->worker,
           worker::Focus{.window = lost->key.id, .focused = false});
  }
  return true;
}

void DisplayModel::TellFocus() {
  const std::optional<WindowKey> focused = stack_.Focused();
  if (focused == told_focus_) {
    return;
  }
  told_focus_ = focused;
  ++tally_.told;
  sessions_.OnFocused(focused);
}

std::optional<WorkerId> DisplayModel::ReadyWorker(
    std::optional<AppId> connection) const {
  const AppState *held = connection ? apps_.Find(*connection) : nullptr;
  const WorkerState *state =
      held != nullptr && held->worker ? workers_.Find(*held->worker) : nullptr;
  if (state == nullptr || state->Pid() == 0 ||
      state->Killing() != Kill::kNone) {
    return std::nullopt;
  }
  return state->Id();
}

// Desktop R28: a message for a found app, to its worker; false while the
// worker has no channel, so that it is kept.
bool DisplayModel::SendToApp(std::size_t app,
                             const scene::KeptMessage &message) {
  const auto id = ReadyWorker(apps_.FoundApp(app));
  return id && SendTo(*id, WireOf(message));
}

// File-tracking R42: `send-menus` for a found app's worker; false while it has
// no channel.
bool DisplayModel::SendMenus(std::size_t app) {
  const auto id = ReadyWorker(apps_.FoundApp(app));
  return id && SendTo(*id, worker::SendMenus{});
}

// Desktop R34: a message for the desktop, to its worker, which the feed then
// counts as told.
bool DisplayModel::SendToDesktop(const DesktopMessage &message) {
  const auto id = ReadyWorker(apps_.Desktop());
  return id && SendTo(*id, WireOf(message));
}

}  // namespace solibre::display
