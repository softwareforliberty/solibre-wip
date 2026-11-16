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
#include "messages.h"
#include "pixels.h"
#include "protocol/seat.h"
#include "protocol/worker.h"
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
  const WorkerId id = workers_.Add(app, screen_.scale).Id();
  apps_.Find(app)->worker = id;
  processes_[id] = Process{};
  if (const auto started = output_->StartWorker(app, id); !started) {
    output_->Print(CannotStartWorkerMessage(output_->Reason(started.error())));
    FailStart(app, id);
  }
}

void DisplayModel::FailStart(AppId app, WorkerId worker) {
  workers_.Remove(worker);
  processes_.erase(worker);
  apps_.Remove(app);
  output_->CloseApp(app);
}

void DisplayModel::OnSeatReply(const SeatPurpose &purpose,
                               const seat::Reply &reply, Millis now) {
  now_ = now;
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
  output_->SendTheme(id);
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

void DisplayModel::ProtocolError(WorkerId id, const std::string &problem) {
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

void DisplayModel::OnEnded(const seat::Ended &ended, Millis now) {
  now_ = now;
  const auto found = std::ranges::find_if(processes_, [&](const auto &entry) {
    return entry.second.pid == ended.pid;
  });
  if (found == processes_.end() || found->second.kill != Kill::kQuiet) {
    return;
  }
  const WorkerId id = found->first;
  apps_.Remove(workers_.Find(id)->App());
  workers_.Remove(id);
  processes_.erase(found);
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
      ProtocolError(id, "first message is not hello");
    } else if (!worker::Agree(*hello)) {
      ProtocolError(id, "no common version");
    } else {
      found->second.hello = true;
    }
    return;
  }
  if (hello != nullptr || state->Ignores(message)) {
    return;
  }
  if (const auto problem = state->Check(message)) {
    ProtocolError(id, *problem);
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
  const std::optional<WindowKey> before = stack_.Focused();
  Window *window = stack_.Place(WindowKey{state.App(), opened.window},
                                opened.title, opened.width, opened.height);
  if (window == nullptr) {
    return;
  }
  window->worker = id;
  state.OnWindow(opened);
  session_.DamageUnits(FrameOf(window->content));
  record_.Changed();
  if (before) {
    if (const Window *lost = stack_.Find(*before)) {
      session_.DamageUnits(FrameGeometry(lost->content).title_bar);
      SendTo(lost->worker, worker::Focus{before->id, false});
    }
  }
  SendTo(id, worker::Focus{opened.window, true});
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
    ProtocolError(state.Id(), lease.error());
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
  const PixelRect box = DeviceBox(window->content, screen_.scale);
  Region above;
  const auto &stacked = stack_.BottomToTop();
  for (auto it = std::ranges::find(stacked, window->key, &Window::key);
       it != stacked.end(); ++it) {
    if (it->key != window->key) {
      above.Add(DeviceBox(FrameOf(it->content), screen_.scale));
    }
  }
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

void DisplayModel::OnAppGone(WorkerState &state) {
  const WorkerId id = state.Id();
  processes_[id].app_gone = true;
  for (const WindowKey &key : KeysOf(id)) {
    Window *window = stack_.Find(key);
    window->unresponsive = true;
    session_.DamageUnits(FrameOf(window->content));
    record_.Changed();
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

void DisplayModel::RemoveWindow(const WindowKey &key) {
  const Window *window = stack_.Find(key);
  if (window == nullptr) {
    return;
  }
  session_.DamageUnits(FrameOf(window->content));
  stack_.Remove(key);
  closing_.erase(key);
  record_.Changed();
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
  window.shown = std::move(shown->lease);
  window.buffer = shown->buffer;
  if (previous) {
    state->Returned(previous_buffer, std::move(previous));
    SendTo(window.worker, worker::Release{previous_buffer});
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
  if (const auto due = record_.NextWrite(now); due && *due <= now) {
    const bool written = output_->WriteRecord(WindowRecord::Text(
        stack_,
        [this](WorkerId id) {
          const auto found = processes_.find(id);
          return found == processes_.end() ? 0 : found->second.pid;
        },
        screen_.scale));
    record_.Attempted(now, written);
  }
}

bool DisplayModel::WantsFrame() const { return session_.WantsFrame(); }

Frame DisplayModel::BuildFrame(std::size_t buffer) {
  for (const Window &window : stack_.BottomToTop()) {
    const WorkerState *state = workers_.Find(window.worker);
    if (state != nullptr && state->HasPending(window.key.id)) {
      ShowPending(*stack_.Find(window.key));
    }
  }
  return session_.BuildFrame(buffer, stack_);
}

void DisplayModel::FrameShown(std::size_t buffer) {
  session_.FrameShown(buffer);
}

std::optional<DisplayModel::Millis> DisplayModel::NextDeadline() const {
  std::optional<Millis> earliest = record_.NextWrite(now_);
  for (const auto &entry : closing_) {
    if (!earliest || entry.second < *earliest) {
      earliest = entry.second;
    }
  }
  return earliest;
}

}  // namespace solibre::display
