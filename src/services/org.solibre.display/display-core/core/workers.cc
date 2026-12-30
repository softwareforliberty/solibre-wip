#include "workers.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "drawing/geometry.h"
#include "pixels.h"
#include "protocol/worker.h"
#include "scene/kept_messages.h"
#include "scene/menus.h"
#include "windows.h"

namespace solibre::display {

namespace {

namespace worker = protocol::worker;

std::string Number(std::uint32_t value) { return std::to_string(value); }

// The core names no scene header but the menus (display-escape), so a rule
// broken is told by its number and not its wording.
std::string RuleProblem(std::string_view what, std::uint32_t rule) {
  return std::string(what) + " break Limits rule " + Number(rule);
}

// Whether the message is a request only the desktop makes (desktop R34).
bool IsDesktopRequest(const worker::FromWorker &message) {
  return std::holds_alternative<worker::Activate>(message) ||
         std::holds_alternative<worker::QuitApp>(message) ||
         std::holds_alternative<worker::OpenSettings>(message) ||
         std::holds_alternative<worker::OpenAbout>(message) ||
         std::holds_alternative<worker::MenusDropped>(message) ||
         std::holds_alternative<worker::Pick>(message);
}

}  // namespace

std::vector<scene::MenuItemSpec> ItemsOf(
    const std::vector<worker::MenuItem> &items) {
  std::vector<scene::MenuItemSpec> specs;
  specs.reserve(items.size());
  for (const worker::MenuItem &item : items) {
    specs.push_back(scene::SpecOfWire(item));
  }
  return specs;
}

std::uint32_t SyncClock::Send(Millis now) {
  outstanding_ = ++last_;
  sent_at_ = now;
  sent_since_ = false;
  return last_;
}

std::optional<std::uint32_t> SyncClock::AfterSend(Millis now) {
  if (outstanding_) {
    sent_since_ = true;
    return std::nullopt;
  }
  return Send(now);
}

std::optional<std::uint32_t> SyncClock::Synced(std::uint32_t serial,
                                               Millis now) {
  if (outstanding_ != serial) {
    return std::nullopt;
  }
  outstanding_.reset();
  if (!sent_since_) {
    return std::nullopt;
  }
  return Send(now);
}

std::optional<SyncClock::Millis> SyncClock::Deadline() const {
  if (!outstanding_) {
    return std::nullopt;
  }
  return sent_at_ + kDeadline;
}

std::optional<WindowSize> ResizeState::Next(const WindowSize &wanted,
                                            Millis now) {
  if (outstanding_) {
    return std::nullopt;
  }
  if (wanted == sent_) {
    due_.reset();
    return std::nullopt;
  }
  if (due_ && now < *due_) {
    return std::nullopt;
  }
  return wanted;
}

void ResizeState::Taken(const WindowSize &size) {
  outstanding_ = size;
  sent_ = size;
  due_.reset();
}

void ResizeState::Refused(Millis now) { due_ = now + kRetryAfter; }

bool ResizeState::Answered(const WindowSize &size) {
  if (!outstanding_ || *outstanding_ != size) {
    return false;
  }
  outstanding_.reset();
  return true;
}

std::optional<WindowSize> WorkerState::NextResize(std::uint32_t window,
                                                  const WindowSize &wanted,
                                                  ResizeState::Millis now) {
  const auto found = windows_.find(window);
  if (found == windows_.end() || found->second.removed) {
    return std::nullopt;
  }
  return found->second.resize.Next(wanted, now);
}

void WorkerState::ResizeSent(std::uint32_t window, const WindowSize &size,
                             bool taken, ResizeState::Millis now) {
  const auto found = windows_.find(window);
  if (found == windows_.end() || found->second.removed) {
    return;
  }
  if (taken) {
    found->second.resize.Taken(size);
  } else {
    found->second.resize.Refused(now);
  }
}

std::vector<std::uint32_t> WorkerState::ResizesDue(
    ResizeState::Millis now) const {
  std::vector<std::uint32_t> due;
  for (const auto &[id, open] : windows_) {
    const auto time = open.resize.Due();
    if (!open.removed && time && *time <= now) {
      due.push_back(id);
    }
  }
  return due;
}

std::optional<ResizeState::Millis> WorkerState::ResizeDeadline() const {
  std::optional<ResizeState::Millis> earliest;
  for (const auto &[id, open] : windows_) {
    const auto time = open.resize.Due();
    if (!open.removed && time && (!earliest || *time < *earliest)) {
      earliest = time;
    }
  }
  return earliest;
}

bool WorkerState::IsCurrent(const Buffer &buffer, const Open &window) const {
  return std::cmp_equal(buffer.width, DevicePixels(window.width, scale_)) &&
         std::cmp_equal(buffer.height, DevicePixels(window.height, scale_));
}

void WorkerState::OnResized(const worker::Resized &resized) {
  const auto found = windows_.find(resized.window);
  if (found == windows_.end()) {
    return;
  }
  Open &open = found->second;
  open.resize.Answered(
      WindowSize{.width = resized.width, .height = resized.height});
  open.width = resized.width;
  open.height = resized.height;
  // A buffer of the old size the core had released is the worker's to close.
  std::erase_if(buffers_, [&](const auto &entry) {
    return entry.second.window == resized.window &&
           entry.second.state == State::kFree && !IsCurrent(entry.second, open);
  });
}

std::optional<std::string> WorkerState::CheckKind(
    const worker::Window &window) const {
  if (window.kind == worker::WindowKind::kNormal) {
    return std::nullopt;
  }
  const bool apps_kind = window.kind == worker::WindowKind::kPanel ||
                         window.kind == worker::WindowKind::kPopUp;
  if (apps_kind && !desktop_) {
    return std::nullopt;
  }
  if (apps_kind) {
    return "window " + Number(window.window) +
           " is a panel window or a pop-up, from the desktop";
  }
  if (!desktop_) {
    return "window " + Number(window.window) +
           " is a desktop window, from an app that is not the desktop";
  }
  // A menu, its submenu and a menu of the dock's own: three (R36).
  const std::size_t most = window.kind == worker::WindowKind::kMenu ? 3 : 1;
  const auto open = std::ranges::count_if(windows_, [&](const auto &entry) {
    return entry.second.kind == window.kind && !entry.second.removed;
  });
  if (std::cmp_greater_equal(open, most)) {
    return "window " + Number(window.window) +
           " is more desktop windows of its kind than the most";
  }
  return std::nullopt;
}

std::optional<std::string> WorkerState::CheckWindow(
    const worker::Window &window) const {
  if (windows_.contains(window.window)) {
    return "window " + Number(window.window) + " is open already";
  }
  if (const auto kind = CheckKind(window)) {
    return kind;
  }
  if (windows_.size() >= kMaxWindows) {
    return "more than 256 windows";
  }
  if (DevicePixels(window.width, scale_) > kMaxDevicePixels ||
      DevicePixels(window.height, scale_) > kMaxDevicePixels) {
    return "window " + Number(window.window) +
           " is more than 8192 device pixels across";
  }
  std::int64_t total = DevicePixelsOf(window.width, window.height);
  for (const auto &[id, open] : windows_) {
    total += open.removed ? 0 : DevicePixelsOf(open.width, open.height);
  }
  if (total > kMaxTotalDevicePixels) {
    return "windows are more than 64 Mi device pixels in all";
  }
  return std::nullopt;
}

std::int64_t WorkerState::DevicePixelsOf(int width, int height) const {
  return std::int64_t{DevicePixels(width, scale_)} *
         DevicePixels(height, scale_);
}

std::optional<std::string> WorkerState::CheckBuffer(
    const worker::Buffer &buffer) const {
  const auto found = windows_.find(buffer.window);
  if (found == windows_.end()) {
    return "buffer " + Number(buffer.buffer) + " is for window " +
           Number(buffer.window) + ", which is not open";
  }
  const auto wide =
      static_cast<std::uint32_t>(DevicePixels(found->second.width, scale_));
  const auto high =
      static_cast<std::uint32_t>(DevicePixels(found->second.height, scale_));
  if (buffer.width != wide || buffer.height != high) {
    return "buffer " + Number(buffer.buffer) +
           " is not its window's size in device pixels";
  }
  const std::uint32_t row = buffer.width * 4;
  if (buffer.stride < row || buffer.stride > row + kStrideSlack ||
      buffer.stride % 4 != 0) {
    return "buffer " + Number(buffer.buffer) +
           " has a stride that is not a multiple of 4 from its width in "
           "bytes to 256 more";
  }
  if (buffers_.contains(buffer.buffer)) {
    return "buffer " + Number(buffer.buffer) + " is in use";
  }
  // The old-size buffers the core still holds do not count (Limits).
  const auto of_window = static_cast<std::size_t>(
      std::ranges::count_if(buffers_, [&](const auto &entry) {
        return entry.second.window == buffer.window &&
               IsCurrent(entry.second, found->second);
      }));
  if (of_window >= kMaxBuffersPerWindow) {
    return "window " + Number(buffer.window) + " has 2 buffers already";
  }
  return std::nullopt;
}

std::optional<std::string> WorkerState::CheckResized(
    const worker::Resized &resized) const {
  const auto found = windows_.find(resized.window);
  if (found == windows_.end() || found->second.removed) {
    return "resized for window " + Number(resized.window) +
           ", which is not open";
  }
  const auto &outstanding = found->second.resize.Outstanding();
  if (!outstanding) {
    return "resized for window " + Number(resized.window) +
           ", which has no resize outstanding";
  }
  if (*outstanding !=
      WindowSize{.width = resized.width, .height = resized.height}) {
    return "resized for window " + Number(resized.window) +
           " is not the size of its resize";
  }
  return std::nullopt;
}

std::optional<std::string> WorkerState::CheckFrame(
    const worker::Frame &frame) const {
  if (!windows_.contains(frame.window)) {
    return "frame for window " + Number(frame.window) + ", which is not open";
  }
  const auto buffer = buffers_.find(frame.buffer);
  if (buffer == buffers_.end() || buffer->second.window != frame.window) {
    return "frame names buffer " + Number(frame.buffer) +
           ", which is not one of its window's";
  }
  if (buffer->second.state != State::kFree) {
    return "frame names buffer " + Number(frame.buffer) +
           ", which the core holds";
  }
  return std::nullopt;
}

std::optional<std::string> WorkerState::Check(
    const worker::FromWorker &message) const {
  if (const auto *window = std::get_if<worker::Window>(&message)) {
    return CheckWindow(*window);
  }
  if (const auto *buffer = std::get_if<worker::Buffer>(&message)) {
    return CheckBuffer(*buffer);
  }
  if (const auto *frame = std::get_if<worker::Frame>(&message)) {
    return CheckFrame(*frame);
  }
  if (const auto *resized = std::get_if<worker::Resized>(&message)) {
    return CheckResized(*resized);
  }
  return CheckOther(message);
}

// Desktop R34: a request is the desktop's alone.
std::optional<std::string> WorkerState::CheckRequest() const {
  if (!desktop_) {
    return "a request of the desktop, from an app that is not the desktop";
  }
  return std::nullopt;
}

// Desktop R39, text-editor R16: a `raise-window` names a normal window of
// the worker's connection.
std::optional<std::string> WorkerState::CheckRaise(
    const worker::RaiseWindow &raise) const {
  const auto open = windows_.find(raise.window);
  if (open == windows_.end() ||
      open->second.kind != worker::WindowKind::kNormal) {
    return "raise-window names window " + Number(raise.window) +
           ", which is not one of its normal windows";
  }
  return std::nullopt;
}

// Text-editor R14: an `open-document` is not the desktop's, and its path is
// absolute and of 1 to 4,095 bytes.
std::optional<std::string> WorkerState::CheckOpenDocument(
    const worker::OpenDocument &open) const {
  if (desktop_) {
    return "open-document from the desktop";
  }
  if (!scene::IsOpenablePath(open.path)) {
    return "open-document's path is not absolute, or is not 1 to 4,095 bytes";
  }
  return std::nullopt;
}

// System-settings R7: only a connection with the theme right may ask for a
// variant.
std::optional<std::string> WorkerState::CheckSetVariant() const {
  if (!theme_right_) {
    return "set-variant from a connection without the theme right";
  }
  return std::nullopt;
}

// What a message that names a window or a sync, and no more, must name.
std::optional<std::string> WorkerState::CheckOther(
    const worker::FromWorker &message) const {
  if (IsDesktopRequest(message)) {
    return CheckRequest();
  }
  if (const auto *raise = std::get_if<worker::RaiseWindow>(&message)) {
    return CheckRaise(*raise);
  }
  if (const auto *open = std::get_if<worker::OpenDocument>(&message)) {
    return CheckOpenDocument(*open);
  }
  if (std::holds_alternative<worker::SetVariant>(message)) {
    return CheckSetVariant();
  }
  if (const auto *gone = std::get_if<worker::WindowGone>(&message)) {
    return CheckOpen(gone->window, "window ", " is not open");
  }
  if (const auto *cursor = std::get_if<worker::Cursor>(&message)) {
    return CheckOpen(cursor->window, "cursor for window ",
                     ", which is not open");
  }
  if (const auto *titled = std::get_if<worker::WindowTitle>(&message)) {
    return CheckOpen(titled->window, "window-title for window ",
                     ", which is not open");
  }
  return CheckSyncOrMenu(message);
}

// What a `synced`, a `menu` or a `menus-end` must be; any other message is
// no more than the worker's to send.
std::optional<std::string> WorkerState::CheckSyncOrMenu(
    const worker::FromWorker &message) const {
  if (const auto *synced = std::get_if<worker::Synced>(&message)) {
    if (clock_.Outstanding() != synced->serial) {
      return "synced " + Number(synced->serial) +
             " is not the outstanding sync";
    }
  } else if (std::holds_alternative<worker::Settled>(message)) {
    if (settles_sent_ == settles_answered_) {
      return "settled with no settle outstanding";
    }
  } else if (const auto *menu = std::get_if<worker::Menu>(&message)) {
    return CheckMenu(*menu);
  } else if (const auto *end = std::get_if<worker::MenusEnd>(&message)) {
    return CheckMenusEnd(*end);
  }
  return std::nullopt;
}

// The window is one the worker has open, or the problem, made of the words
// before and after its number.
std::optional<std::string> WorkerState::CheckOpen(
    std::uint32_t window, std::string_view before,
    std::string_view after) const {
  if (windows_.contains(window)) {
    return std::nullopt;
  }
  return std::string(before) + Number(window) + std::string(after);
}

std::optional<std::string> WorkerState::CheckMenusEnd(
    const worker::MenusEnd &end) const {
  if (!in_set_ || counting_ || menus_seen_ != end.count) {
    return "menus-end outside a menu set, or with another count";
  }
  return std::nullopt;
}

std::optional<std::string> WorkerState::CheckMenu(
    const worker::Menu &menu) const {
  if (!in_set_) {
    return "menu outside a menu set";
  }
  if (counting_) {
    return "menu before the lists of the one before it ended";
  }
  if (menu.menu != menus_seen_) {
    return "menu is not the next of its set";
  }
  if (const auto head = scene::CheckMenuHead(menu.menu, menu.title); !head) {
    return RuleProblem("menus", static_cast<std::uint32_t>(head.error()));
  }
  return std::nullopt;
}

void WorkerState::OnMenusBegin() {
  in_set_ = true;
  menus_seen_ = 0;
  counting_.reset();
}

void WorkerState::OnMenu(const worker::Menu &menu) {
  if (in_set_) {
    counting_.emplace();
    counting_->count = menu.count;
  }
}

std::expected<std::reference_wrapper<WorkerState::Counting>, std::string>
WorkerState::ListFor(std::uint32_t target, std::uint32_t list) {
  if (!counting_ || target != menus_seen_) {
    return std::unexpected("menu-items outside its menu");
  }
  // The own list is named 0, a submenu's list by its item, which is not 0.
  const bool is_own_list = list == 0;
  if (is_own_list == counting_->own_ended) {
    return std::unexpected(
        "menu-items of a list that is not the next of its menu");
  }
  return std::ref(*counting_);
}

std::optional<std::string> WorkerState::OnMenuItems(
    const worker::MenuItems &batch) {
  const auto found = ListFor(batch.target, batch.list);
  if (!found) {
    return found.error();
  }
  Counting &open = found->get();
  if (!open.list) {
    if (!open.own_ended && batch.count != open.count) {
      return "menu-items with another count than its menu";
    }
    open.list.emplace(batch.count);
  }
  const std::vector<scene::MenuItemSpec> items = ItemsOf(batch.items);
  if (const auto checked = scene::CheckItemBatch(items, open.own_ended);
      !checked) {
    return RuleProblem("menu-items",
                       static_cast<std::uint32_t>(checked.error()));
  }
  if (!open.list->Add(items.size())) {
    return "menu-items past their count";
  }
  if (!open.own_ended) {
    open.submenus_owed += static_cast<std::uint32_t>(
        std::ranges::count_if(items, &scene::MenuItemSpec::is_submenu));
  }
  return std::nullopt;
}

std::optional<std::string> WorkerState::OnMenuItemsEnd(
    const worker::MenuItemsEnd &end) {
  const auto found = ListFor(end.target, end.list);
  if (!found) {
    return found.error();
  }
  Counting &open = found->get();
  const scene::ItemCount list =
      open.list.value_or(scene::ItemCount(open.own_ended ? 0 : open.count));
  if (!list.Complete()) {
    return "menu-items-end short of its count";
  }
  open.list.reset();
  if (open.own_ended) {
    --open.submenus_owed;
  } else {
    open.own_ended = true;
  }
  if (open.submenus_owed == 0) {
    counting_.reset();
    ++menus_seen_;
  }
  return std::nullopt;
}

void WorkerState::OnMenusEnd() {
  in_set_ = false;
  counting_.reset();
}

bool WorkerState::Ignores(const worker::FromWorker &message) const {
  std::uint32_t window = 0;
  if (const auto *buffer = std::get_if<worker::Buffer>(&message)) {
    window = buffer->window;
  } else if (const auto *frame = std::get_if<worker::Frame>(&message)) {
    window = frame->window;
  } else if (const auto *cursor = std::get_if<worker::Cursor>(&message)) {
    window = cursor->window;
  } else if (const auto *resized = std::get_if<worker::Resized>(&message)) {
    window = resized->window;
  } else if (const auto *titled = std::get_if<worker::WindowTitle>(&message)) {
    window = titled->window;
  } else {
    return false;
  }
  const auto found = windows_.find(window);
  return found != windows_.end() && found->second.removed;
}

void WorkerState::SettleSent() { ++settles_sent_; }

// A window made after `settles_answered_` settles were sent was made after
// the oldest outstanding settle was, so that settle doesn't cover it.
std::vector<std::uint32_t> WorkerState::OnSettled() {
  std::vector<std::uint32_t> covered;
  for (const auto &[id, window] : windows_) {
    if (!window.removed && window.settles_sent_at_open <= settles_answered_) {
      covered.push_back(id);
    }
  }
  ++settles_answered_;
  return covered;
}

void WorkerState::OnWindow(const worker::Window &window) {
  windows_.insert_or_assign(
      window.window, Open{.width = window.width,
                          .height = window.height,
                          .removed = false,
                          .kind = window.kind,
                          .resize = ResizeState(WindowSize{
                              .width = window.width, .height = window.height}),
                          .settles_sent_at_open = settles_sent_});
  held_window_ = true;
}

void WorkerState::DropBuffers(std::uint32_t window) {
  for (auto it = buffers_.begin(); it != buffers_.end();) {
    it = it->second.window == window ? buffers_.erase(it) : std::next(it);
  }
  pending_.erase(window);
}

void WorkerState::OnWindowGone(std::uint32_t window) {
  DropBuffers(window);
  windows_.erase(window);
}

std::vector<std::uint32_t> WorkerState::RemoveWindow(std::uint32_t window) {
  std::vector<std::uint32_t> held;
  const auto found = windows_.find(window);
  if (found == windows_.end()) {
    return held;
  }
  for (const auto &[id, buffer] : buffers_) {
    if (buffer.window == window && buffer.state != State::kFree) {
      held.push_back(id);
    }
  }
  DropBuffers(window);
  found->second.removed = true;
  return held;
}

bool WorkerState::HasWindow(std::uint32_t window) const {
  const auto found = windows_.find(window);
  return found != windows_.end() && !found->second.removed;
}

void WorkerState::OnBuffer(const worker::Buffer &buffer,
                           std::unique_ptr<PixelLease> lease) {
  buffers_[buffer.buffer] =
      Buffer{.pixels = std::int64_t{buffer.width} * buffer.height,
             .width = buffer.width,
             .height = buffer.height,
             .window = buffer.window,
             .state = State::kFree,
             .lease = std::move(lease)};
}

std::int64_t WorkerState::BufferPixels(std::uint32_t buffer) const {
  const auto found = buffers_.find(buffer);
  return found == buffers_.end() ? 0 : found->second.pixels;
}

std::optional<std::uint32_t> WorkerState::OnFrame(const worker::Frame &frame) {
  std::optional<std::uint32_t> replaced;
  if (const auto earlier = pending_.find(frame.window);
      earlier != pending_.end()) {
    replaced = earlier->second;
    buffers_[earlier->second].state = State::kFree;
    DropIfOld(earlier->second);
  }
  buffers_[frame.buffer].state = State::kPending;
  pending_[frame.window] = frame.buffer;
  return replaced;
}

std::optional<WorkerState::Shown> WorkerState::TakePending(
    std::uint32_t window) {
  const auto pending = pending_.find(window);
  if (pending == pending_.end()) {
    return std::nullopt;
  }
  Buffer &buffer = buffers_[pending->second];
  buffer.state = State::kShown;
  Shown shown{.buffer = pending->second, .lease = std::move(buffer.lease)};
  pending_.erase(pending);
  return shown;
}

void WorkerState::Returned(std::uint32_t buffer,
                           std::unique_ptr<PixelLease> lease) {
  if (const auto found = buffers_.find(buffer); found != buffers_.end()) {
    found->second.state = State::kFree;
    found->second.lease = std::move(lease);
    DropIfOld(buffer);
  }
}

// A free buffer of a size its window no longer has is the worker's to close:
// the core keeps no record of it.
void WorkerState::DropIfOld(std::uint32_t buffer) {
  const auto found = buffers_.find(buffer);
  if (found == buffers_.end() || found->second.state != State::kFree) {
    return;
  }
  const auto window = windows_.find(found->second.window);
  if (window != windows_.end() && !IsCurrent(found->second, window->second)) {
    buffers_.erase(found);
  }
}

WorkerState &WorkerTable::Add(AppId app, double scale, bool desktop,
                              bool theme_right) {
  const WorkerId id = next_++;
  return workers_.try_emplace(id, id, app, scale, desktop, theme_right)
      .first->second;
}

WorkerState *WorkerTable::FindByPid(std::int32_t pid) {
  const auto found = std::ranges::find_if(
      workers_, [pid](const auto &entry) { return entry.second.Pid() == pid; });
  return found == workers_.end() ? nullptr : &found->second;
}

WorkerState *WorkerTable::Find(WorkerId id) {
  const auto found = workers_.find(id);
  return found == workers_.end() ? nullptr : &found->second;
}

const WorkerState *WorkerTable::Find(WorkerId id) const {
  const auto found = workers_.find(id);
  return found == workers_.end() ? nullptr : &found->second;
}

}  // namespace solibre::display
