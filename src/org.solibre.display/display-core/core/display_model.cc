#include "display_model.h"

#include <algorithm>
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

#include "apps.h"
#include "decorations.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "input_events.h"
#include "messages.h"
#include "pixels.h"
#include "protocol/seat.h"
#include "protocol/worker.h"
#include "router.h"
#include "scene.h"
#include "seat_queue.h"
#include "session.h"
#include "window_record.h"
#include "windows.h"
#include "workers.h"

namespace solibre::display {

namespace {

namespace seat = protocol::seat;
namespace worker = protocol::worker;

constexpr std::uint8_t kSigKill = 9;

// Builds one function object from several, for `std::visit`.
template <typename... Handlers>
struct Overloaded : Handlers... {
  using Handlers::operator()...;
};
template <typename... Handlers>
Overloaded(Handlers...) -> Overloaded<Handlers...>;

// A content box in logical units, in device pixels.
PixelRect DeviceBox(const PixelRect &units, double scale) {
  return {DevicePixels(units.x, scale), DevicePixels(units.y, scale),
          DevicePixels(units.width, scale), DevicePixels(units.height, scale)};
}

}  // namespace

DisplayModel::DisplayModel(const ScreenGeometry &screen, Theme theme,
                           TextShaper &shaper, PixelMapper &mapper,
                           CoreOutput &output)
    : screen_(screen),
      output_(&output),
      mapper_(&mapper),
      session_(screen, std::move(theme), shaper),
      stack_(screen.LogicalWidth(), screen.LogicalHeight()) {}

std::optional<AppId> DisplayModel::OnAppConnection(std::int32_t peer_pid) {
  return apps_.Add(peer_pid);
}

void DisplayModel::OnAppAdopted(AppId app, Millis now) {
  now_ = now;
  StartWorkerFor(app);
}

void DisplayModel::StartWorkerFor(AppId app) {
  const WorkerId id = workers_.Add(app, screen_.scale).Id();
  apps_.Find(app)->worker = id;
  processes_[id] = Process{};
  if (const auto started = output_->StartWorker(app, id); !started) {
    output_->Print(CannotStartWorkerMessage(output_->Reason(started.error())));
    FailStart(app, id);
  }
}

void DisplayModel::FailStart(AppId app, WorkerId id) {
  output_->CloseChannel(id);
  workers_.Remove(id);
  processes_.erase(id);
  RemoveAppWindows(app);
  apps_.Remove(app);
  output_->CloseApp(app);
}

void DisplayModel::RemoveAppWindows(AppId app) {
  for (const WindowKey &key : KeysOfApp(app)) {
    RemoveWindow(key);
  }
}

void DisplayModel::SetStartup(std::vector<std::string> titles) {
  startup_titles_ = titles;
  startup_ = StartupQueue(std::move(titles));
}

void DisplayModel::OnSeatReply(const SeatPurpose &purpose,
                               const seat::Reply &reply, Millis now) {
  now_ = now;
  if (const auto *client = std::get_if<StartsTestClient>(&purpose)) {
    if (reply.status != seat::ReplyStatus::kOk &&
        client->entry < startup_titles_.size()) {
      output_->Print(CannotStartTestClientMessage(
          startup_titles_[client->entry],
          output_->Reason(static_cast<int>(reply.value))));
    }
    return;
  }
  const auto *starts = std::get_if<StartsWorker>(&purpose);
  WorkerState *state =
      starts == nullptr ? nullptr : workers_.Find(starts->worker);
  if (state == nullptr) {
    return;
  }
  const WorkerId id = state->Id();
  if (reply.status != seat::ReplyStatus::kOk) {
    output_->Print(CannotStartWorkerMessage(
        output_->Reason(static_cast<int>(reply.value))));
    FailStart(state->App(), id);
    return;
  }
  Process &process = processes_[id];
  process.pid = static_cast<std::int32_t>(reply.value);
  if (process.kill != Kill::kNone) {
    output_->Request(SignalsWorker{id}, seat::Signal{process.pid, kSigKill});
    return;
  }
  // The opening messages are one send for the sync.
  output_->Send(id, worker::Hello{1, worker::kMaxVersion});
  output_->Send(id, worker::Start{apps_.NextSession(state->App())});
  output_->SendTheme(id, CurrentVariant());
  SyncAfterSend(*state);
}

void DisplayModel::SyncAfterSend(WorkerState &state) {
  if (const auto serial = state.Clock().AfterSend(now_)) {
    output_->Send(state.Id(), worker::Sync{*serial});
  }
}

void DisplayModel::SendTo(WorkerId id, const CoreMessage &message) {
  WorkerState *state = workers_.Find(id);
  if (state == nullptr) {
    return;
  }
  output_->Send(id, message);
  if (!std::holds_alternative<worker::Sync>(message) &&
      !std::holds_alternative<worker::Release>(message)) {
    SyncAfterSend(*state);
  }
}

void DisplayModel::KillWorker(WorkerId id, Kill kind) {
  Process &process = processes_[id];
  if (process.kill != Kill::kNone) {
    return;
  }
  process.kill = kind;
  if (process.pid != 0) {
    output_->Request(SignalsWorker{id}, seat::Signal{process.pid, kSigKill});
  }
}

void DisplayModel::OnProtocolError(WorkerId id, const std::string &problem) {
  if (!processes_.contains(id)) {
    return;
  }
  output_->Print(WorkerProblemMessage(processes_[id].pid, problem));
  KillWorker(id, Kill::kCrash);
}

void DisplayModel::EndWorker(WorkerId id) {
  const WorkerState *state = workers_.Find(id);
  if (state == nullptr || processes_[id].kill != Kill::kNone) {
    return;
  }
  KillWorker(id, Kill::kQuiet);
  output_->CloseApp(state->App());
}

bool DisplayModel::HoldsWindowOf(WorkerId id) const {
  return std::ranges::any_of(stack_.BottomToTop(), [id](const Window &window) {
    return window.worker == id;
  });
}

void DisplayModel::OnChannelClosed(WorkerId id) {
  if (processes_.contains(id)) {
    KillWorker(id, Kill::kCrash);
  }
}

void DisplayModel::OnEnded(const seat::Ended &ended, Millis now) {
  now_ = now;
  const auto found = std::ranges::find_if(processes_, [&](const auto &entry) {
    return entry.second.pid == ended.pid;
  });
  if (found == processes_.end()) {
    return;
  }
  const WorkerId id = found->first;
  const Kill kill = found->second.kill;
  const AppId app = workers_.Find(id)->App();
  output_->RemoveReconnectSocket(ended.pid);
  output_->CloseChannel(id);
  workers_.Remove(id);
  processes_.erase(found);
  if (kill == Kill::kQuiet) {
    apps_.Remove(app);
  } else if (kill == Kill::kNone && ended.how == seat::EndedHow::kExited &&
             ended.value == 0) {
    RemoveAppWindows(app);
    apps_.Remove(app);
    output_->CloseApp(app);
  } else {
    OnCrash(app, ended);
  }
}

void DisplayModel::OnCrash(AppId app, const seat::Ended &ended) {
  output_->Print(WorkerEndedMessage(ended.pid, ended.how, ended.value));
  if (apps_.RecordCrash(app, now_)) {
    output_->Print(KeepsFailingMessage(apps_.Find(app)->peer_pid));
    RemoveAppWindows(app);
    apps_.Remove(app);
    output_->CloseApp(app);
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
  const auto found = processes_.find(id);
  if (state == nullptr || found == processes_.end()) {
    return;
  }
  const auto *hello = std::get_if<worker::Hello>(&message);
  if (!found->second.hello) {
    if (hello == nullptr) {
      OnProtocolError(id, "first message is not hello");
    } else if (!worker::Agree(*hello)) {
      OnProtocolError(id, "no common version");
    } else {
      found->second.hello = true;
    }
    return;
  }
  if (hello != nullptr || state->Ignores(message)) {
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
          [&](const worker::AppGone &) { OnAppGone(state); },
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
  Window *window = stack_.Place(key, opened.title, opened.width, opened.height);
  if (window == nullptr) {
    return;
  }
  window->worker = id;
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

void DisplayModel::Recreate(WorkerState &state, Window &window,
                            const worker::Window &opened) {
  session_.DamageUnits(FrameOf(window.content));
  window.worker = state.Id();
  window.title = opened.title;
  window.content.width = opened.width;
  window.content.height = opened.height;
  window.buffer = 0;
  state.OnWindow(opened);
  apps_.Recreated(state.App(), opened.window);
  session_.DamageUnits(FrameOf(window.content));
  if (stack_.Focused() == window.key) {
    SendTo(state.Id(), worker::Focus{opened.window, true});
  }
  MarkRecord();
}

void DisplayModel::Handle(WorkerState &state, const worker::WindowGone &gone) {
  const WorkerId id = state.Id();
  state.OnWindowGone(gone.window);
  RemoveWindow(WindowKey{state.App(), gone.window});
  if (processes_[id].app_gone && !HoldsWindowOf(id)) {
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

void DisplayModel::Handle(WorkerState &state, const worker::Frame &frame) {
  Window *window = stack_.Find(WindowKey{state.App(), frame.window});
  if (window == nullptr) {
    return;
  }
  if (const auto replaced = state.OnFrame(frame)) {
    SendTo(state.Id(), worker::Release{*replaced});
  }
  ClearRestartMark(state, *window);
  const PixelRect box = DeviceBox(window->content, screen_.scale);
  const Region above = CoveredAbove(*window);
  bool on_screen = false;
  for (const worker::Rect &rect : frame.damage) {
    const PixelRect cut = Intersect(
        PixelRect{box.x + rect.x, box.y + rect.y, rect.width, rect.height},
        box);
    session_.Damage(cut);
    on_screen = on_screen || (!cut.Empty() && !above.Covers(cut));
  }
  if (!on_screen) {
    ShowPending(*window);
  }
}

// A first frame of a restarted worker, from a worker that answers, lifts the
// window's mark.
void DisplayModel::ClearRestartMark(const WorkerState &state, Window &window) {
  if (restarting_.erase(window.key) > 0 &&
      !processes_[state.Id()].unresponsive &&
      !processes_[state.Id()].app_gone) {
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
  processes_[id].app_gone = true;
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
  MarkRecord();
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
  for (const auto &[id, process] : processes_) {
    if (process.pid != 0) {
      SendTo(id, worker::Variant{variant});
    }
  }
}

void DisplayModel::SetUnresponsive(WorkerId id, bool unresponsive) {
  Process &process = processes_[id];
  if (process.unresponsive == unresponsive) {
    return;
  }
  process.unresponsive = unresponsive;
  // A window of a worker whose app is gone stays marked until it is removed.
  if (!unresponsive && process.app_gone) {
    return;
  }
  for (const WindowKey &key : KeysOf(id)) {
    Window *window = stack_.Find(key);
    window->unresponsive = unresponsive;
    session_.DamageUnits(FrameOf(window->content));
  }
  MarkRecord();
}

void DisplayModel::CheckWatchdog(WorkerId id, Process &process) {
  const WorkerState *state = workers_.Find(id);
  const auto deadline =
      state == nullptr ? std::nullopt : state->Clock().Deadline();
  if (!deadline || process.kill != Kill::kNone || now_ < *deadline) {
    return;
  }
  if (!process.unresponsive) {
    SetUnresponsive(id, true);
    output_->Print(WorkerNotRespondingMessage(process.pid));
  }
  if (now_ >= *deadline + kKillWait) {
    output_->Print(WorkerMissedDeadlinesMessage(process.pid));
    KillWorker(id, Kill::kCrash);
  }
}

void DisplayModel::MarkRecord() {
  const std::string text = WindowRecord::Text(stack_, PidOf(), screen_.scale);
  if (text != record_text_) {
    record_text_ = text;
    record_.Changed();
  }
}

void DisplayModel::CloseWindow(const WindowKey &key, Millis now) {
  now_ = now;
  const Window *window = stack_.Find(key);
  if (window == nullptr || closing_.contains(key)) {
    return;
  }
  SendTo(window->worker, worker::Close{key.id});
  closing_.emplace(key, now + kCloseWait);
}

void DisplayModel::OnTime(Millis now) {
  now_ = now;
  if (const auto entry = startup_.Next(now)) {
    if (const auto started =
            output_->StartTestClient(entry->index, entry->title);
        !started) {
      output_->Print(CannotStartTestClientMessage(
          entry->title, output_->Reason(started.error())));
    }
  }
  RemoveUnansweredCloses(now);
  for (const AppTable::Expired &lapsed : apps_.TakeExpired(now)) {
    RemoveWindow(WindowKey{lapsed.app, lapsed.window});
  }
  for (auto &[id, process] : processes_) {
    CheckWatchdog(id, process);
  }
  if (const auto due = record_.NextWrite(now); due && *due <= now) {
    const bool written = output_->WriteRecord(
        WindowRecord::Text(stack_, PidOf(), screen_.scale));
    record_.Attempted(now, written);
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
      state->RemoveWindow(key.id);
    }
    RemoveWindow(key);
    if (!HoldsWindowOf(id)) {
      EndWorker(id);
    }
  }
}

WindowRecord::PidOf DisplayModel::PidOf() const {
  return [this](WorkerId id) {
    const auto found = processes_.find(id);
    return found == processes_.end() ? 0 : found->second.pid;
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
  return session_.BuildFrame(buffer, stack_, router_.CloseHovered());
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
  consider(apps_.NextDeadline());
  for (const auto &[id, process] : processes_) {
    consider(KillDeadline(id, process));
  }
  return earliest;
}

// When a worker that has not answered in time is to be killed, as long as no
// kill is under way.
std::optional<DisplayModel::Millis> DisplayModel::KillDeadline(
    WorkerId id, const Process &process) const {
  const WorkerState *state = workers_.Find(id);
  const auto deadline =
      state == nullptr ? std::nullopt : state->Clock().Deadline();
  if (!deadline || process.kill != Kill::kNone) {
    return std::nullopt;
  }
  return process.unresponsive ? *deadline + kKillWait : *deadline;
}

}  // namespace solibre::display
