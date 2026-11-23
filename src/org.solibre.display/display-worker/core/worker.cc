#include "worker.h"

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

#include "app_session.h"
#include "core_session.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "layout.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "unicode.h"
#include "window_buffers.h"
#include "worker_output.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;
namespace worker = protocol::worker;

std::unexpected<std::string> Problem(std::string text) {
  return std::unexpected(std::move(text));
}

// The layout of a window's committed tree in its content box.
Layout LayOutWindow(const Tree &tree) {
  return LayOut(tree, {static_cast<double>(tree.Width()),
                       static_cast<double>(tree.Height())});
}

// The microseconds from `started` to `finished`, kept in `draw-time`'s range.
std::uint32_t DrawTime(std::int64_t started, std::int64_t finished) {
  constexpr std::int64_t kLongest = 10000000;
  return static_cast<std::uint32_t>(
      std::clamp<std::int64_t>(finished - started, 0, kLongest));
}

worker::Hello OurHello() { return {worker::kMinVersion, worker::kMaxVersion}; }

// The core's view of a window: its title and its size in units.
worker::Window Described(WindowId id, const Window &window) {
  return {id, window.title, window.tree.Width(), window.tree.Height()};
}

}  // namespace

Worker::Worker(WorkerOutput &output, UnicodeText &text)
    : output_(&output),
      text_(&text),
      trees_(1),
      core_(std::make_unique<CoreSession>(output, true)) {
  output_->ToCore(OurHello());
}

// ----- The core's side.

std::expected<void, std::string> Worker::OnCore(worker::FromCore message) {
  if (core_ != nullptr) {
    return OnHandshake(std::move(message));
  }
  return OnReady(std::move(message));
}

std::expected<void, std::string> Worker::OnHandshake(worker::FromCore message) {
  auto step = core_->OnMessage(std::move(message));
  if (!step) {
    return Problem(step.error());
  }
  std::optional<CoreHandshake> done = *std::move(step);
  if (!done) {
    return {};
  }
  return TakeHandshake(*std::move(done));
}

std::expected<void, std::string> Worker::TakeHandshake(
    CoreHandshake handshake) {
  const bool rescale = ready_ && handshake.scale != scale_;
  auto used = output_->UseTheme(handshake.theme, handshake.scale,
                                std::move(handshake.fonts));
  if (!used) {
    return Problem(used.error());
  }
  theme_ = std::move(handshake.theme);
  variant_ = handshake.variant;
  scale_ = handshake.scale;
  trees_.SetScale(scale_);
  const std::uint32_t session = core_->Session().value_or(0);
  core_.reset();
  if (ready_) {
    Reshow(rescale);
    return {};
  }
  ready_ = true;
  app_ = std::make_unique<AppSession>(session);
  output_->ToApp(app::Hello{app::kMinVersion, app::kMaxVersion});
  output_->ToApp(app::Session{session});
  return {};
}

void Worker::OnPointer(const worker::Pointer &pointer) {
  const Window *window = trees_.Committed(pointer.window);
  if (window == nullptr || app_gone_) {
    return;
  }
  const Layout &layout = shown_.at(pointer.window).layout;
  for (const app::Region &event :
       regions_.OnPointer(pointer.window, window->tree, layout, pointer)) {
    ToApp(event);
  }
}

void Worker::ToApp(const app::FromWorker &message) { output_->ToApp(message); }

std::expected<void, std::string> Worker::OnReady(worker::FromCore message) {
  if (const auto *variant = std::get_if<worker::Variant>(&message)) {
    variant_ = variant->variant == worker::ThemeVariant::kDark
                   ? Variant::kDark
                   : Variant::kLight;
    Redraw();
  } else if (const auto *pointer = std::get_if<worker::Pointer>(&message)) {
    OnPointer(*pointer);
  } else if (const auto *key = std::get_if<worker::Key>(&message)) {
    OnKey(*key);
  } else if (const auto *focus = std::get_if<worker::Focus>(&message)) {
    OnFocus(*focus);
  } else if (const auto *close = std::get_if<worker::Close>(&message)) {
    OnClose(*close);
  } else if (const auto *sync = std::get_if<worker::Sync>(&message)) {
    sync_ = sync->serial;
    Flush();
  } else if (const auto *release = std::get_if<worker::Release>(&message)) {
    for (auto &entry : shown_) {
      entry.second.buffers.Release(release->buffer);
    }
    Flush();
  } else {
    return Problem("unexpected message");
  }
  return {};
}

void Worker::OnKey(const worker::Key &key) {
  if (!app_gone_) {
    ToApp(app::Key{key.window, key.keysym, key.text, key.pressed});
  }
}

void Worker::OnFocus(const worker::Focus &focus) {
  if (!app_gone_) {
    ToApp(app::Focus{focus.window, focus.focused});
  }
}

void Worker::OnClose(const worker::Close &close) {
  if (app_gone_) {
    CloseWindow(close.window);
  } else {
    ToApp(app::Close{close.window});
  }
}

void Worker::OnChannelLost() {
  core_.reset();
  sync_.reset();
}

void Worker::OnReconnected() {
  core_ = std::make_unique<CoreSession>(*output_, false);
  output_->ToCore(OurHello());
}

// ----- The app's side.

bool Worker::Decodes(std::optional<app::MessageId> id) {
  return app_ != nullptr && app_->Decodes(id);
}

std::expected<void, std::string> Worker::OnApp(app::FromApp message) {
  if (app_ == nullptr || app_gone_) {
    return {};
  }
  const auto step = app_->OnMessage(message);
  if (!step) {
    return Problem(step.error());
  }
  if (*step == AppSession::Step::kConsumed) {
    return {};
  }
  if (std::holds_alternative<app::Commit>(message)) {
    Commit();
    return {};
  }
  return OnScene(std::move(message));
}

std::expected<void, std::string> Worker::OnScene(app::FromApp message) {
  auto *surface = std::get_if<app::SetSurface>(&message);
  if (surface == nullptr) {
    return trees_.Apply(message);
  }
  auto pixels = output_->MapPixels(std::move(surface->pixels),
                                   static_cast<int>(surface->pixel_width),
                                   static_cast<int>(surface->pixel_height),
                                   static_cast<int>(surface->stride));
  if (!pixels) {
    return Problem(pixels.error());
  }
  return trees_.Apply(message, *pixels);
}

void Worker::OnAppGone() {
  if (app_gone_) {
    return;
  }
  app_gone_ = true;
  // What the app left uncommitted is never shown (R24), whoever closes a
  // window after.
  trees_.DropPending();
  Announce(worker::AppGone{});
  ExitWhenDone();
}

// ----- Windows, buffers and frames.

void Worker::Commit() {
  const CommitResult result = trees_.Commit();
  for (const WindowId id : result.destroyed) {
    Remove(id);
  }
  for (const NewWindow &created : result.created) {
    Show(created.id, *trees_.Committed(created.id));
  }
  for (const ChangedWindow &changed : result.changed) {
    Shown &shown = shown_.at(changed.id);
    const Tree &tree = trees_.Committed(changed.id)->tree;
    Layout laid = LayOutWindow(tree);
    shown.buffers.Damage(
        ChangeDamage(changed, shown.layout, tree, laid, tree, scale_)
            .Intersect(shown.buffers.Size()));
    shown.layout = std::move(laid);
    shown.dirty = true;
  }
  Flush();
}

bool Worker::Handshaking() const { return ready_ && core_ != nullptr; }

void Worker::Announce(const ToCoreMessage &message) {
  if (!Handshaking()) {
    output_->ToCore(message);
  }
}

void Worker::AnnounceBuffer(BufferId buffer, WindowId window) {
  if (!Handshaking()) {
    output_->SendBuffer(buffer, window);
  }
}

// Makes the window's buffers, and sends them unless a new core channel is
// still in its handshake: `Reshow` sends them when it is done.
bool Worker::MakeBuffers(WindowId id, Shown &shown) {
  const PixelRect size = shown.buffers.Size();
  for (std::size_t slot = 0; slot < WindowBuffers::kSlots; ++slot) {
    // The reason is printed where the failure is known (R21).
    const auto buffer = output_->MakeBuffer(size.width, size.height);
    if (!buffer) {
      output_->Exit(1);
      return false;
    }
    shown.buffers.Give(slot, *buffer);
    AnnounceBuffer(*buffer, id);
  }
  return true;
}

void Worker::Show(WindowId id, const Window &window) {
  Announce(Described(id, window));
  Shown &shown =
      shown_
          .emplace(id, Shown{WindowBuffers(BufferSize(window.tree, scale_)),
                             false, LayOutWindow(window.tree)})
          .first->second;
  if (MakeBuffers(id, shown)) {
    shown.dirty = true;
  }
}

void Worker::DropBuffers(const Shown &shown) {
  for (std::size_t slot = 0; slot < WindowBuffers::kSlots; ++slot) {
    if (shown.buffers.IdOf(slot) != 0) {
      output_->DropBuffer(shown.buffers.IdOf(slot));
    }
  }
}

void Worker::Remove(WindowId id) {
  const auto found = shown_.find(id);
  if (found == shown_.end()) {
    return;
  }
  Announce(worker::WindowGone{id});
  DropBuffers(found->second);
  regions_.Forget(id);
  shown_.erase(found);
}

void Worker::CloseWindow(WindowId id) {
  if (trees_.Apply(app::DestroyWindow{id}).has_value()) {
    Commit();
  }
  ExitWhenDone();
}

void Worker::ExitWhenDone() {
  if (app_gone_ && shown_.empty()) {
    output_->Exit(0);
  }
}

// Draws the window into a free buffer and sends the frame, which lists the
// damage of the slot it drew into; false when no buffer is free.
bool Worker::Draw(WindowId id, Shown &shown) {
  const std::optional<std::size_t> slot = shown.buffers.Pick();
  if (!slot) {
    return false;
  }
  const Region region = shown.buffers.DamageOf(*slot);
  shown.dirty = false;
  if (region.Empty()) {
    return true;
  }
  const std::int64_t started = output_->Now();
  DrawList list;
  DrawWindow(list, trees_.Committed(id)->tree, shown.layout, theme_, variant_,
             output_->Shaper(), scale_);
  const BufferId buffer = shown.buffers.IdOf(*slot);
  output_->Draw(buffer, list, region);
  worker::Frame frame;
  frame.window = id;
  frame.buffer = buffer;
  for (const PixelRect &rect : region.Rects()) {
    frame.damage.push_back({rect.x, rect.y, rect.width, rect.height});
  }
  frame.draw_time = DrawTime(started, output_->Now());
  output_->ToCore(frame);
  shown.buffers.Held(*slot);
  return true;
}

void Worker::Flush() {
  // Nothing is sent on a channel whose handshake is not done: `Reshow` sends
  // every window in full when it is.
  if (Handshaking()) {
    return;
  }
  bool waiting = false;
  for (auto &[id, shown] : shown_) {
    if (shown.dirty && !Draw(id, shown)) {
      waiting = true;
    }
  }
  if (sync_ && !waiting) {
    output_->ToCore(worker::Synced{*sync_});
    sync_.reset();
  }
}

void Worker::Redraw() {
  for (auto &entry : shown_) {
    entry.second.buffers.Damage(Region(entry.second.buffers.Size()));
    entry.second.dirty = true;
  }
  Flush();
}

// A new core channel's handshake is done: every buffer is released, remade
// when the scale changed, and every window is told again with a full frame.
void Worker::Reshow(bool rescale) {
  for (auto &[id, shown] : shown_) {
    const Window &window = *trees_.Committed(id);
    if (rescale) {
      DropBuffers(shown);
      shown = Shown{WindowBuffers(BufferSize(window.tree, scale_)), false,
                    std::move(shown.layout)};
    } else {
      shown.buffers.ReleaseAll();
    }
    Announce(Described(id, window));
    if (rescale && !MakeBuffers(id, shown)) {
      return;
    }
    if (!rescale) {
      for (std::size_t slot = 0; slot < WindowBuffers::kSlots; ++slot) {
        AnnounceBuffer(shown.buffers.IdOf(slot), id);
      }
    }
    shown.buffers.Damage(Region(shown.buffers.Size()));
    shown.dirty = !Draw(id, shown);
  }
  if (app_gone_) {
    Announce(worker::AppGone{});
  }
  Flush();
}

}  // namespace solibre::display
