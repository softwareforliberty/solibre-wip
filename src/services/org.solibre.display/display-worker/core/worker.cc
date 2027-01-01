#include "worker.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "app_role.h"
#include "app_session.h"
#include "core_session.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "interaction.h"
#include "layout.h"
#include "menu_item_copy.h"
#include "menu_list.h"
#include "motion.h"
#include "pop_up_menu.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/limits.h"
#include "scene/menus.h"
#include "scene/text_layout.h"
#include "scene/unicode.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "window_buffers.h"
#include "window_scene.h"
#include "worker_output.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;
namespace worker = protocol::worker;

std::unexpected<std::string> Problem(std::string text) {
  return std::unexpected(std::move(text));
}

// The microseconds from `started` to `finished`, kept in `draw-time`'s range.
std::uint32_t DrawTime(std::int64_t started, std::int64_t finished) {
  constexpr std::int64_t kLongest = 10000000;
  return static_cast<std::uint32_t>(
      std::clamp<std::int64_t>(finished - started, 0, kLongest));
}

// The earlier of two optional times, either of which may be none.
std::optional<std::int64_t> Earlier(std::optional<std::int64_t> first,
                                    std::optional<std::int64_t> second) {
  if (!first || !second) {
    return first ? first : second;
  }
  return std::min(*first, *second);
}

worker::Hello OurHello() {
  return {.min_version = worker::kMinVersion,
          .max_version = worker::kMaxVersion};
}

// The core's view of a window: its title, its size in units as it is now, its
// minimum and whether it may be resized.
worker::Window Described(WindowId id, const Window &window, int width,
                         int height) {
  return {.window = id,
          .title = window.title,
          .width = width,
          .height = height,
          .min_width = window.min_width,
          .min_height = window.min_height,
          .resizable = window.resizable,
          .kind = static_cast<worker::WindowKind>(window.kind),
          .x = window.x,
          .y = window.y,
          .buttons = window.buttons,
          .owner = window.owner};
}

// The most entries a `menu-items` batch holds.
constexpr std::size_t kBatchMost = 32;

// A list of `items` as batches of `menu-items` and the end, `list` 0 for the
// menu's own or the id of the submenu item it belongs to.
void AppendList(std::uint32_t menu, std::uint32_t list,
                const std::vector<scene::MenuItemSpec> &items,
                std::vector<ToCoreMessage> &set) {
  for (std::size_t from = 0; from < items.size(); from += kBatchMost) {
    worker::MenuItems batch{.target = menu,
                            .list = list,
                            .count = static_cast<std::uint32_t>(items.size()),
                            .items = {}};
    const std::size_t stop = std::min(items.size(), from + kBatchMost);
    for (std::size_t at = from; at < stop; ++at) {
      const scene::MenuItemSpec &item = items.at(at);
      batch.items.push_back(
          MenuItemAs<worker::MenuItem>(item, item.is_submenu));
    }
    set.emplace_back(std::move(batch));
  }
  set.emplace_back(worker::MenuItemsEnd{.target = menu, .list = list});
}

// The menus as the core is to have them: for each, its `menu` with the
// count, the lists of its items and of its submenus, between a begin and an
// end.
std::vector<ToCoreMessage> MenuSet(const scene::AppMenus &menus) {
  std::vector<ToCoreMessage> set;
  set.emplace_back(worker::MenusBegin{});
  std::uint32_t index = 0;
  for (const scene::MenuSpec &spec : menus.Menus()) {
    set.emplace_back(
        worker::Menu{.menu = index,
                     .title = spec.title,
                     .count = static_cast<std::uint32_t>(spec.items.size())});
    AppendList(index, 0, spec.items, set);
    for (const scene::MenuItemSpec &item : spec.items) {
      if (item.is_submenu) {
        AppendList(index, item.item, item.submenu, set);
      }
    }
    ++index;
  }
  set.emplace_back(worker::MenusEnd{
      .settings = menus.Settings(),
      .count = static_cast<std::uint32_t>(menus.Menus().size())});
  return set;
}

worker::ThemeVariant ThemeVariantOf(Variant variant) {
  return variant == Variant::kDark ? worker::ThemeVariant::kDark
                                   : worker::ThemeVariant::kLight;
}

Variant VariantOf(worker::ThemeVariant variant) {
  return variant == worker::ThemeVariant::kDark ? Variant::kDark
                                                : Variant::kLight;
}

// The app's About values, as the `app` interface carries them (toolkit-parts
// R31).
app::AboutValues AboutOf(const worker::AboutValues &about) {
  return {.name = about.name,
          .id = about.id,
          .icon = about.icon,
          .version = about.version,
          .build = about.build,
          .developer = about.developer,
          .summary = about.summary,
          .copyright = about.copyright,
          .website = about.website,
          .support = about.support,
          .issues = about.issues,
          .license = about.license,
          .credits = about.credits};
}

// How long a refused menu set waits before it is sent again.
constexpr std::int64_t kMenuRetry = 16000;

}  // namespace

Worker::Worker(WorkerOutput &output, UnicodeText &text)
    : output_(&output),
      text_(&text),
      outbox_(output),
      trees_(1),
      core_(std::make_unique<CoreSession>(output, true)) {
  trees_.SetRole(role_);
  SendToCore(OurHello());
}

// ----- The core's side.

std::expected<void, std::string> Worker::OnCore(worker::FromCore message) {
  if (core_ != nullptr) {
    return OnHandshake(std::move(message));
  }
  auto handled = OnReady(std::move(message));
  EndEvent();
  return handled;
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
  theme_text_ = std::move(handshake.theme_text);
  variant_ = handshake.variant;
  scale_ = handshake.scale;
  if (!ready_) {
    role_.SetDesktop(handshake.desktop);
    role_.SetThemeRight(handshake.theme_right);
    bundle_ = std::move(handshake.bundle);
    opening_ = handshake.opening;
    about_ = AboutOf(handshake.about);
  }
  if (handshake.screen_width > 0) {
    screen_width_ = handshake.screen_width;
    screen_height_ = handshake.screen_height;
  }
  trees_.SetScale(scale_);
  trees_.SetScreenHeight(screen_height_);
  layouter_ = std::make_unique<TextLayouter>(output_->Shaper(), *text_, scale_);
  Restyle();
  SetVariant(variant_);
  const std::uint32_t session = core_->Session().value_or(0);
  core_.reset();
  if (ready_) {
    // A settle ping held for the old core is answered, but is no `settled`
    // of the new one (steadier-speed-checks R19).
    settles_.Orphan();
    Reshow(rescale);
    if (app_ != nullptr && app_->Joined()) {
      SendEnvironment();
      SendTheme();
    }
    // A request that the restarted core lost is corrected (R8).
    TellVariantIfNew();
    return {};
  }
  ready_ = true;
  app_ = std::make_unique<AppSession>(session);
  // The handshake is no event of R48's: nothing is kept of it and no ping
  // follows it.
  std::ignore = output_->ToApp(app::Hello{.min_version = app::kMinVersion,
                                          .max_version = app::kMaxVersion});
  std::ignore = output_->ToApp(app::Session{session});
  return {};
}

void Worker::OnPointer(const worker::Pointer &pointer) {
  const auto found = shown_.find(pointer.window);
  if (found == shown_.end()) {
    return;
  }
  if (PopUpMenu *menu = trees_.ScrollableMenuOf(pointer.window)) {
    // R43: the pointer on an arrow row of a menu steps its items.
    constexpr double kPointerSteps = 256;
    menu->Rest(pointer.y / kPointerSteps, output_->Now());
  }
  found->second.scene.OnPointer(pointer, output_->Now(), Styled());
  SendSceneEvents(found->first, found->second.scene);
  HoverMenuRow(pointer);
  Flush();
}

// The one door to the app.
void Worker::ToApp(const app::FromWorker &message, app::KeepDrags drags) {
  outbox_.Send(message, drags);
}

// Desktop R42: the screen's size and the scale, in the app's units, once the
// core has said the screen's size.
void Worker::SendEnvironment() {
  if (screen_width_ <= 0 || app_gone_) {
    return;
  }
  constexpr double kScaleSteps = 256;
  const auto scale = static_cast<std::uint32_t>(
      std::max(1.0, std::round(scale_ * kScaleSteps)));
  // Like the handshake, no event of R48's: nothing is kept of it and no ping
  // follows it.
  // The first one says whether an `open` waits (text-editor R14).
  const bool opening = !environment_sent_ && (opening_ || !held_opens_.empty());
  if (!environment_sent_) {
    TellVariant(true);
  }
  std::ignore = output_->ToApp(app::Environment{.scale = scale,
                                                .width = screen_width_,
                                                .height = screen_height_,
                                                .desktop = role_.Desktop(),
                                                .bundle = bundle_,
                                                .opening = opening,
                                                .theme = role_.ThemeRight(),
                                                .about = about_});
  environment_sent_ = true;
  for (const std::string &path : std::exchange(held_opens_, {})) {
    ToApp(app::Open{path});
  }
}

void Worker::SendTheme() {
  if (app_gone_ || theme_text_.empty()) {
    return;
  }
  const auto variant = variant_ == Variant::kDark ? app::ThemeVariant::kDark
                                                  : app::ThemeVariant::kLight;
  std::ignore = output_->SendTheme(theme_text_, variant);
}

void Worker::TellVariant(bool at_once) {
  app_variant_ = variant_;
  const std::optional<app::FromWorker> told =
      role_
          .ToApp(worker::Variant{.variant = ThemeVariantOf(variant_),
                                 .requested = false})
          .value_or(std::nullopt);
  if (!told) {
    return;
  }
  if (at_once) {
    std::ignore = output_->ToApp(*told);
  } else {
    ToApp(*told);
  }
}

void Worker::TellVariantIfNew() {
  if (environment_sent_ && !app_gone_ && app_variant_ != variant_) {
    TellVariant(false);
  }
}

void Worker::OnOpen(const std::string &path) {
  if (environment_sent_) {
    if (!app_gone_) {
      ToApp(app::Open{path});
    }
  } else if (held_opens_.size() < scene::kMaxKeptOpens) {
    held_opens_.push_back(path);
  }
}

void Worker::SendPing(std::optional<std::uint32_t> serial) {
  if (!serial) {
    return;
  }
  if (const auto taken = outbox_.SendPing(*serial)) {
    pings_.Taken(*taken);
  }
}

void Worker::EndEvent() {
  SendPing(pings_.AfterEvent(output_->Now(), outbox_.TakeGave()));
}

bool Worker::WantsAppWritable() const {
  return !app_gone_ && outbox_.WantsWritable();
}

void Worker::OnAppWritable() {
  for (const std::uint32_t serial : outbox_.OnWritable()) {
    pings_.Taken(serial);
    settles_.Taken(serial);
  }
  // File-tracking R42: the desktop can take messages again, so the core is to
  // send the focused set it dropped.
  if (outbox_.WantsMenus()) {
    outbox_.AskedMenus();
    AskMenusAgain();
  }
}

// Tells the core the focused set was dropped; a refusal is tried again 16 ms
// later.
void Worker::AskMenusAgain() {
  ask_due_.reset();
  const auto sent = output_->ToCore(worker::MenusDropped{});
  if (sent && !*sent) {
    ask_due_ = output_->Now() + kMenuRetry;
  }
}

// Gives an input message of the core to its handler; false for any other.
bool Worker::OnInput(const worker::FromCore &message) {
  if (const auto *pointer = std::get_if<worker::Pointer>(&message)) {
    OnPointer(*pointer);
  } else if (const auto *key = std::get_if<worker::Key>(&message)) {
    OnKey(*key);
  } else if (const auto *scroll = std::get_if<worker::Scroll>(&message)) {
    OnScroll(*scroll);
  } else if (const auto *focus = std::get_if<worker::Focus>(&message)) {
    OnFocus(*focus);
  } else if (const auto *close = std::get_if<worker::Close>(&message)) {
    OnClose(*close);
  } else if (const auto *resize = std::get_if<worker::Resize>(&message)) {
    OnResize(*resize);
  } else {
    return false;
  }
  return true;
}

// The messages that are the worker's own to take: the screen, the theme
// variant, a sync and a released buffer. Whether the message was one of them.
bool Worker::OnState(const worker::FromCore &message) {
  if (const auto *screen = std::get_if<worker::Screen>(&message)) {
    screen_width_ = screen->width;
    screen_height_ = screen->height;
    trees_.SetScreenHeight(screen_height_);
    if (app_ != nullptr && app_->Joined()) {
      SendEnvironment();
    }
  } else if (const auto *variant = std::get_if<worker::Variant>(&message)) {
    variant_ = VariantOf(variant->variant);
    SetVariant(variant_);
    // The app that asked for this switch knows it already (R8).
    if (!variant->requested) {
      TellVariantIfNew();
    }
    Flush();
  } else if (const auto *sync = std::get_if<worker::Sync>(&message)) {
    sync_ = sync->serial;
    Flush();
  } else if (const auto *release = std::get_if<worker::Release>(&message)) {
    OnRelease(release->buffer);
    Flush();
  } else {
    return false;
  }
  return true;
}

std::expected<void, std::string> Worker::OnReady(worker::FromCore message) {
  if (OnInput(message) || OnState(message)) {
    return {};
  }
  if (const auto *open = std::get_if<worker::Open>(&message)) {
    OnOpen(open->path);
    return {};
  }
  if (std::holds_alternative<worker::SendMenus>(message)) {
    SendMenus();
    return {};
  }
  if (std::holds_alternative<worker::Settle>(message)) {
    OnSettle();
    return {};
  }
  const auto relayed = RelayToApp(message);
  if (!relayed) {
    return Problem(relayed.error());
  }
  if (!*relayed) {
    return Problem("unexpected message");
  }
  return {};
}

// Desktop R28, R33: what the core sends the app, as the app interface says
// it; none of it is for an app that has gone.
std::expected<bool, std::string> Worker::RelayToApp(
    const worker::FromCore &message) {
  auto given = role_.ToApp(message);
  if (!given) {
    return std::unexpected(std::move(given.error()));
  }
  const std::optional<app::FromWorker> &relayed = *given;
  if (!relayed) {
    return false;
  }
  // File-tracking R42: a pick of an item the app doesn't hold, or holds
  // disabled, goes no further.
  if (const auto *picked = std::get_if<worker::Picked>(&message)) {
    const scene::MenuItemSpec *const held = trees_.Menus().Find(picked->item);
    if (held == nullptr || !held->enabled) {
      return true;
    }
  }
  if (!app_gone_) {
    ToApp(*relayed);
  }
  return true;
}

// Desktop R34: the desktop's requests go to the core as the core's.
std::expected<bool, std::string> Worker::RelayToCore(
    const app::FromApp &message) {
  const auto request = role_.ToCore(message);
  if (!request) {
    return std::unexpected(request.error());
  }
  const std::optional<DesktopRequest> &asked = *request;
  if (!asked) {
    return false;
  }
  // An app raises its own normal windows, and no other (text-editor R16).
  if (const auto *raise = std::get_if<worker::RaiseWindow>(&*asked);
      raise != nullptr && !role_.Desktop()) {
    const Window *own = trees_.Committed(raise->window);
    if (own == nullptr || own->kind != app::WindowKind::kNormal) {
      return std::unexpected(
          "a raise-window of a window that is not the "
          "app's own normal window");
    }
  }
  if (const auto *variant = std::get_if<worker::SetVariant>(&*asked)) {
    app_variant_ = VariantOf(variant->variant);
  }
  std::visit([this](const auto &sent) { Announce(sent); }, *asked);
  return true;
}

// Tells the core the shape the pointer is over when it changed (R50).
void Worker::SendCursor(WindowId window, WindowScene &scene) {
  if (const auto shape = scene.TakeCursor()) {
    Announce(worker::Cursor{.window = window, .shape = *shape});
  }
}

// Desktop R26: tells the app the pointer came onto or left a button that asked
// to hear it. An input event: nothing of it is kept for a full connection.
void Worker::SendHovered(WindowScene &scene) {
  for (const app::Hovered &event : scene.TakeHovered()) {
    if (!app_gone_) {
      ToApp(event);
    }
  }
}

// Files-app R44: the fields whose focus changed, in order. The outbox keeps
// the newest of each field while the connection is full.
void Worker::SendFieldFocus(WindowScene &scene) {
  for (const app::FieldFocus &change : scene.TakeFieldFocus()) {
    if (!app_gone_) {
      ToApp(change);
      // The toolkit's text input hears the same change (file-tracking R40).
      ToApp(app::TextFocus{.window = change.window,
                           .node = change.node,
                           .focused = change.focused});
    }
  }
  // A text area's focus is the toolkit's text input's alone.
  for (const app::TextFocus &change : scene.TakeAreaFocus()) {
    if (!app_gone_) {
      ToApp(change);
    }
  }
}

// File-tracking R39: the presses and drags on plain fields, which the
// toolkit's text input places the caret by, after the focus they gave.
void Worker::SendTextPointers(WindowScene &scene) {
  for (const app::TextPointer &pointer : scene.TakeTextPointers()) {
    if (!app_gone_) {
      ToApp(pointer);
    }
  }
}

// The presses on boxes, which the app's widgets turn into their values.
void Worker::SendBoxPointers(WindowScene &scene) {
  for (const app::BoxPointer &pointer : scene.TakeBoxPointers()) {
    if (!app_gone_) {
      ToApp(pointer, KeepDragsOf(pointer));
    }
  }
}

// The `keep-drags` of the box `pointer` is of, which the message doesn't
// carry: the newest for a box that is gone.
app::KeepDrags Worker::KeepDragsOf(const app::BoxPointer &pointer) const {
  const Window *window = trees_.Committed(pointer.window);
  const Node *node =
      window == nullptr ? nullptr : window->tree.Find(pointer.node);
  const auto *box =
      node == nullptr ? nullptr : std::get_if<BoxProps>(&node->props);
  return box == nullptr ? app::KeepDrags::kNewest : box->keep_drags;
}

void Worker::SendBoxSizes(WindowScene &scene) {
  for (const app::BoxSized &sized : scene.TakeBoxSizes()) {
    if (!app_gone_) {
      ToApp(sized);
    }
  }
}

void Worker::SendFlips(WindowId window, WindowScene &scene) {
  for (const NodeId node : scene.TakeFlips()) {
    if (const auto change = trees_.Choose(window, node)) {
      if (!app_gone_) {
        ToApp(app::Chosen{.window = window,
                          .node = node,
                          .serial = change->serial,
                          .state = change->state});
      }
      continue;
    }
    const auto serial = trees_.Flip(window, node);
    if (!serial || app_gone_) {
      continue;
    }
    const auto &props =
        std::get<SwitchProps>(trees_.Committed(window)->tree.Find(node)->props);
    ToApp(app::Flipped{
        .window = window, .node = node, .serial = *serial, .on = props.on});
  }
}

// R9: a drag's width is written into the trees, which hold it within the
// divider's range and give the serial, and the app is told as `divided`.
void Worker::SendDividers(WindowId window, WindowScene &scene) {
  for (const DividerMove &move : scene.TakeDividers()) {
    const auto change = trees_.Divide(window, move.node, move.width);
    if (change && !app_gone_) {
      ToApp(app::Divided{.window = window,
                         .node = move.node,
                         .serial = change->serial,
                         .width = change->width});
    }
  }
}

// File-tracking R45: the shown size and the top shown paragraph of each text
// area whose view changed, which the toolkit places presses and the caret's
// vertical moves by.
void Worker::SendTextViewports(WindowScene &scene) {
  for (const app::TextViewport &viewport : scene.TakeTextViewports()) {
    if (!app_gone_) {
      ToApp(viewport);
    }
  }
}

void Worker::SendSceneEvents(WindowId window, WindowScene &scene) {
  SendCursor(window, scene);
  SendFieldFocus(scene);
  SendTextPointers(scene);
  SendBoxPointers(scene);
  SendFlips(window, scene);
  SendDividers(window, scene);
  SendTextViewports(scene);
  const PopUpMenu *menu = trees_.MenuOf(window);
  for (const app::Region &event : scene.TakeEvents()) {
    if (menu != nullptr) {
      OnMenuRegion(window, *menu, event);
    } else if (!app_gone_) {
      ToApp(event);
    }
  }
  for (const app::GridPointer &pointer : scene.TakeGridPointers()) {
    if (!app_gone_) {
      ToApp(pointer);
    }
  }
  SendHovered(scene);
  // Last: the answer may close the window, and with it `scene`.
  AnswerMenuPick();
}

void Worker::OnKey(const worker::Key &key) {
  if (trees_.MenuOf(key.window) != nullptr) {
    OnMenuKey(key);
    return;
  }
  const auto found = shown_.find(key.window);
  bool taken = false;
  std::uint8_t modifiers = 0;
  std::int32_t focus = -1;
  if (found != shown_.end()) {
    taken = found->second.scene.OnKey(key, output_->Now(), Styled());
    modifiers = found->second.scene.HeldModifiers();
    focus = static_cast<std::int32_t>(
        found->second.scene.FocusedControl().value_or(-1));
    SendSceneEvents(found->first, found->second.scene);
    Flush();
  }
  if (!taken && !app_gone_) {
    // The time, in milliseconds, which the toolkit's text input merges a
    // typing run by (file-tracking R40).
    constexpr std::int64_t kMicrosPerMilli = 1000;
    ToApp(app::Key{
        .window = key.window,
        .keysym = key.keysym,
        .text = key.text,
        .pressed = key.pressed,
        .repeat = key.repeat,
        .modifiers = modifiers,
        .focus = focus,
        .time = static_cast<std::uint64_t>(output_->Now() / kMicrosPerMilli)});
  }
}

// The window's scene says which node a scroll moves (R38).
void Worker::OnScroll(const worker::Scroll &scroll) {
  if (PopUpMenu *menu = trees_.ScrollableMenuOf(scroll.window)) {
    OnMenuScroll(*menu, scroll);
    return;
  }
  const auto found = shown_.find(scroll.window);
  if (found == shown_.end()) {
    return;
  }
  found->second.scene.OnScroll(scroll, output_->Now());
  Flush();
}

void Worker::OnRelease(BufferId buffer) {
  for (auto &entry : shown_) {
    if (!entry.second.buffers.Release(buffer) &&
        entry.second.buffers.Closed(buffer)) {
      output_->DropBuffer(buffer);
    }
  }
}

void Worker::OnResize(const worker::Resize &resize) {
  const auto found = shown_.find(resize.window);
  if (found == shown_.end()) {
    return;
  }
  Shown &shown = found->second;
  shown.width = resize.width;
  shown.height = resize.height;
  shown.scene.Resize(SizeD{.width = static_cast<double>(resize.width),
                           .height = static_cast<double>(resize.height)});
  // The buffers the core does not hold are closed at once, the others when it
  // releases them.
  DropAll(shown.buffers.Resize(DeviceSize(shown)));
  Announce(worker::Resized{
      .window = resize.window, .width = resize.width, .height = resize.height});
  if (MakeBuffers(resize.window, shown)) {
    shown.dirty = true;
  }
  if (!app_gone_) {
    ToApp(app::Resized{.window = resize.window,
                       .width = resize.width,
                       .height = resize.height});
  }
  Flush();
}

void Worker::OnFocus(const worker::Focus &focus) {
  if (focus.focused) {
    focused_.insert(focus.window);
  } else {
    focused_.erase(focus.window);
  }
  const auto found = shown_.find(focus.window);
  if (found != shown_.end()) {
    found->second.scene.OnFocus(focus.focused, output_->Now());
    SendSceneEvents(found->first, found->second.scene);
    Flush();
  }
  if (!app_gone_) {
    ToApp(app::Focus{.window = focus.window, .focused = focus.focused});
  }
}

void Worker::OnClose(const worker::Close &close) {
  // The core closed the pop-up itself, on a press outside it or the focus
  // moving: the app is answered none (R25).
  if (pop_up_ == close.window) {
    ClosePopUp(0);
    Flush();
    return;
  }
  if (app_gone_) {
    CloseWindow(close.window);
  } else {
    ToApp(app::Close{close.window});
  }
}

void Worker::OnChannelLost() {
  core_.reset();
  sync_.reset();
  // The new channel is sent the set whole after its handshake.
  menus_due_.reset();
  ask_due_.reset();
}

void Worker::OnReconnected() {
  core_ = std::make_unique<CoreSession>(*output_, false);
  SendToCore(OurHello());
}

// ----- The app's side.

bool Worker::Decodes(std::optional<app::MessageId> id) {
  return app_ != nullptr && app_->Decodes(id);
}

std::expected<void, std::string> Worker::OnApp(app::FromApp message) {
  auto handled = HandleApp(std::move(message));
  EndEvent();
  return handled;
}

void Worker::OnSettle() {
  if (app_gone_) {
    return;
  }
  // The ping held last answers a settle past the cap too (R19).
  if (settles_.Full()) {
    settles_.Cover();
    return;
  }
  const std::uint32_t serial = pings_.TakeSerial();
  const AppOutbox::SettleSend sent = outbox_.SendSettlePing(serial);
  if (sent == AppOutbox::SettleSend::kDropped) {
    // Only a closed outbox drops, and it closes only with `app_gone_` set
    // (OnAppGone), which returned above: so this holds as a safeguard.
    settles_.Cover();
  } else {
    settles_.Add(serial, sent == AppOutbox::SettleSend::kSent);
  }
}

std::expected<void, std::string> Worker::OnPong(const app::Pong &pong) {
  if (!pings_.Awaits(pong.serial)) {
    const SettlePings::Result answered = settles_.Answer(pong.serial);
    switch (answered.kind) {
      case SettlePings::Answered::kSettle:
        for (std::uint32_t settle = 0; settle < answered.covered; ++settle) {
          SendToCore(worker::Settled{});
        }
        return {};
      case SettlePings::Answered::kOrphan:
        return {};
      case SettlePings::Answered::kNone:
        break;
    }
  }
  const auto answered = pings_.Pong(pong.serial, output_->Now());
  if (!answered) {
    return Problem(answered.error());
  }
  if (answered->ends_not_responding) {
    Announce(worker::Responding{});
  }
  SendPing(answered->ping);
  return {};
}

std::expected<void, std::string> Worker::OnCommit() {
  if (auto menus = trees_.CheckPendingMenus(); !menus) {
    return menus;
  }
  Commit();
  return {};
}

// What the worker answers itself, not the scene's or the core's: the commit, a
// pong and a pop-up. Nothing for any other message.
std::optional<std::expected<void, std::string>> Worker::OnOwnMessage(
    const app::FromApp &message) {
  if (std::holds_alternative<app::Commit>(message)) {
    return OnCommit();
  }
  if (const auto *pong = std::get_if<app::Pong>(&message)) {
    return OnPong(*pong);
  }
  if (const auto *open = std::get_if<app::OpenPopUp>(&message)) {
    return OnBeginPopUp(*open);
  }
  if (const auto *batch = std::get_if<app::MenuItems>(&message);
      batch != nullptr && batch->kind == kPopUpList) {
    return OnPopUpBatch(*batch);
  }
  if (const auto *end = std::get_if<app::MenuItemsEnd>(&message);
      end != nullptr && end->kind == kPopUpList) {
    return OnPopUpEnd(*end);
  }
  return std::nullopt;
}

std::expected<void, std::string> Worker::HandleApp(app::FromApp message) {
  if (!AppLive()) {
    return {};
  }
  const auto step = app_->OnMessage(message);
  if (!step) {
    return Problem(step.error());
  }
  if (*step == AppSession::Step::kConsumed) {
    if (app_->Joined() && std::holds_alternative<app::Join>(message)) {
      SendEnvironment();
      SendTheme();
    }
    return {};
  }
  if (auto own = OnOwnMessage(message)) {
    return *std::move(own);
  }
  const auto relayed = RelayToCore(message);
  if (!relayed) {
    return Problem(relayed.error());
  }
  return *relayed ? std::expected<void, std::string>{}
                  : OnScene(std::move(message));
}

std::expected<void, std::string> Worker::OnScene(app::FromApp message) {
  if (auto *set = std::get_if<app::SetAreaText>(&message)) {
    auto text = output_->MapAreaText(std::move(set->text));
    if (!text) {
      return Problem(text.error());
    }
    return trees_.Apply(message, {}, *text);
  }
  if (auto *change = std::get_if<app::ChangeAreaText>(&message)) {
    auto text = output_->MapAreaText(std::move(change->text_memfd));
    if (!text) {
      return Problem(text.error());
    }
    return trees_.Apply(message, {}, *text);
  }
  auto *surface = std::get_if<app::SetSurface>(&message);
  if (surface == nullptr || surface->pixels.bytes == 0) {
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
  // Nothing more is sent the app, no ping and no mark (R48).
  outbox_.Close();
  // A retry of `menus-dropped` was for the app that is gone.
  ask_due_.reset();
  pings_.AppGone();
  settles_.Clear();
  // What the app left uncommitted is never shown (R24), whoever closes a
  // window after.
  trees_.DropPending();
  Announce(worker::AppGone{});
  ExitWhenDone();
}

// ----- Windows, buffers and frames.

void Worker::Commit() { Present(trees_.Commit()); }

void Worker::Present(const CommitResult &result) {
  for (const WindowId id : result.destroyed) {
    Remove(id);
  }
  for (const NewWindow &created : result.created) {
    Show(created.id, *trees_.Committed(created.id));
  }
  for (const ChangedWindow &changed : result.changed) {
    shown_.at(changed.id)
        .scene.OnCommit(trees_.Committed(changed.id)->tree, changed,
                        output_->Now(), Styled());
    SendHovered(shown_.at(changed.id).scene);
    SendFieldFocus(shown_.at(changed.id).scene);
    // A press the commit cancelled waits for no further input.
    SendBoxPointers(shown_.at(changed.id).scene);
  }
  AskScenes(result);
  for (const auto &[id, title] : result.retitled) {
    Announce(worker::WindowTitle{.window = id, .title = title});
  }
  for (const AreaAnswer &answer : result.areas) {
    if (answer.refusal) {
      ToApp(app::AreaRefused{.window = answer.window,
                             .node = answer.node,
                             .reason = *answer.refusal,
                             .serial = answer.serial});
    } else {
      ToApp(app::AreaSet{.window = answer.window,
                         .node = answer.node,
                         .serial = answer.serial});
    }
  }
  SendGridAnswers(result);
  if (result.menus) {
    SendMenus();
  }
  Flush();
}

// Files-app R37, R38, R39 and controls-state-in-app-part-1 R12: gives each
// window the focus moves, the focus request and the scrolls of the commit,
// which it applies in its next frame.
void Worker::AskScenes(const CommitResult &result) {
  for (const FocusMove &move : result.moves) {
    if (const auto found = shown_.find(move.window); found != shown_.end()) {
      found->second.scene.MoveFocusWithin(move);
    }
  }
  for (const FocusRequest &request : result.focus) {
    if (const auto found = shown_.find(request.window); found != shown_.end()) {
      found->second.scene.RequestFocus(request.node);
    }
  }
  for (const ScrollRequest &request : result.scrolls) {
    if (const auto found = shown_.find(request.window); found != shown_.end()) {
      if (request.target) {
        found->second.scene.ScrollToNode(request.node, *request.target);
      } else {
        found->second.scene.ScrollToRow(request.node, request.row);
      }
    }
  }
}

// A grid's cell sets are answered, and then its selection and edit calls are
// made in the order the app made them, which tell the app what they did (R33,
// R34).
void Worker::SendGridAnswers(const CommitResult &result) {
  for (const GridAnswer &answer : result.grids) {
    const auto shown = shown_.find(answer.window);
    if (answer.set == GridSet::kSet) {
      ToApp(app::CellsSet{.window = answer.window, .node = answer.node});
    } else if (answer.set == GridSet::kRefused) {
      ToApp(app::CellsRefused{.window = answer.window, .node = answer.node});
    }
    if (shown == shown_.end()) {
      continue;
    }
    shown->second.scene.OnGrid(answer, output_->Now(), Styled());
    SendSceneEvents(answer.window, shown->second.scene);
  }
}

void Worker::SendMenus() {
  menus_due_.reset();
  if (Handshaking()) {
    return;
  }
  for (const ToCoreMessage &message : MenuSet(trees_.Menus())) {
    const auto sent = output_->ToCore(message);
    // A refused message is refused again, so the set waits for new menus
    // (debug-popup-kills-worker R8).
    if (!sent) {
      return;
    }
    if (!*sent) {
      menus_due_ = output_->Now() + kMenuRetry;
      return;
    }
  }
}

void Worker::SendToCore(const ToCoreMessage &message) {
  std::ignore = output_->ToCore(message);
}

bool Worker::Handshaking() const { return ready_ && core_ != nullptr; }

bool Worker::Announce(const ToCoreMessage &message) {
  return Handshaking() || output_->ToCore(message).has_value();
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

PixelRect Worker::DeviceSize(const Shown &shown) const {
  return {.x = 0,
          .y = 0,
          .width = DevicePixels(shown.width, scale_),
          .height = DevicePixels(shown.height, scale_)};
}

// Desktop R35, Menus: a window of no size takes the size of its content, laid
// out in the room a window may have; an anchored one is below its anchor's
// title in the bar, at its left, at the bar's bottom.
PixelRect Worker::FitAndPlace(WindowId id, const Window &window) {
  PixelRect place{.x = window.x,
                  .y = window.y,
                  .width = window.tree.Width(),
                  .height = window.tree.Height()};
  if (window.tree.Width() == 0 && layouter_ != nullptr) {
    const SizeD content = ContentSize(window);
    place.width = static_cast<int>(std::ceil(content.width));
    place.height = static_cast<int>(std::ceil(content.height));
  }
  if (window.anchor >= 0) {
    PlaceBelowAnchor(window, place);
  }
  if (place.width != window.tree.Width() || place.x != window.x ||
      place.y != window.y) {
    trees_.Fit(id, place.x, place.y, place.width, place.height);
  }
  return place;
}

// The size of the window's content laid out in the room a window may have.
SizeD Worker::ContentSize(const Window &window) {
  const Layout laid = LayOut(window.tree, SizeD{.width = 4096, .height = 4096},
                             theme_, *layouter_);
  double right = 1;
  double bottom = 1;
  for (const Placement &entry : laid.Entries()) {
    if (entry.id != 0) {
      right = std::max(right, entry.box.x + entry.box.width);
      bottom = std::max(bottom, entry.box.y + entry.box.height);
    }
  }
  return {.width = right, .height = bottom};
}

// Moves the place of an anchored window below its anchor's title in the bar,
// at its left, at the bar's bottom.
void Worker::PlaceBelowAnchor(const Window &window, PixelRect &place) {
  for (const auto &[bar_id, bar] : shown_) {
    const Window *bar_window = trees_.Committed(bar_id);
    if (bar_window == nullptr || bar_window->kind != app::WindowKind::kBar) {
      continue;
    }
    if (const auto box =
            bar.scene.Laid().Box(static_cast<NodeId>(window.anchor))) {
      place.x = bar_window->x + static_cast<int>(std::lround(box->x));
      place.y = bar_window->y + bar_window->tree.Height();
    }
  }
}

bool Worker::Show(WindowId id, const Window &window) {
  const PixelRect place = FitAndPlace(id, window);
  const bool announced = Announce(worker::Window{
      .window = id,
      .title = window.title,
      .width = place.width,
      .height = place.height,
      .min_width = window.min_width,
      .min_height = window.min_height,
      .resizable = window.resizable,
      .kind = window.pop_up ? worker::WindowKind::kPopUp
                            : static_cast<worker::WindowKind>(window.kind),
      .x = place.x,
      .y = place.y,
      .buttons = window.buttons,
      .owner = window.owner});
  // A window the encoder refused is forgotten: the core never hears of it, so
  // no buffer is sent for it (debug-popup-kills-worker R7).
  if (!announced) {
    trees_.Discard(id);
    return false;
  }
  Shown &shown = shown_
                     .emplace(id, Shown{.scene = WindowScene(id, window.tree),
                                        .buffers = WindowBuffers(
                                            BufferSize(window.tree, scale_)),
                                        .dirty = false,
                                        .resolve_cost = 0,
                                        .width = window.tree.Width(),
                                        .height = window.tree.Height()})
                     .first->second;
  shown.scene.SetVariant(variant_);
  shown.scene.OnCreate(output_->Now(), Styled());
  if (MakeBuffers(id, shown)) {
    shown.dirty = true;
  }
  return true;
}

void Worker::DropAll(const std::vector<BufferId> &buffers) {
  for (const BufferId buffer : buffers) {
    output_->DropBuffer(buffer);
  }
}

// Closes every buffer of the window: its slots' and those a resize retired.
void Worker::DropBuffers(const Shown &shown) {
  for (std::size_t slot = 0; slot < WindowBuffers::kSlots; ++slot) {
    if (shown.buffers.IdOf(slot) != 0) {
      output_->DropBuffer(shown.buffers.IdOf(slot));
    }
  }
  DropAll(shown.buffers.Retiring());
}

void Worker::Remove(WindowId id) {
  focused_.erase(id);
  if (pop_up_ == id) {
    pop_up_.reset();
  }
  // A menu window closing closes its submenu (R36).
  if (submenu_ && submenu_->window == id) {
    submenu_.reset();
  } else if (submenu_ && submenu_->menu == id) {
    CloseSubmenu();
  }
  // Its window closing closes its pop-up menu (R25).
  if (pop_up_) {
    const Window *pop_up = trees_.Committed(*pop_up_);
    if (pop_up != nullptr && pop_up->owner == id) {
      ClosePopUp(0);
    }
  }
  outbox_.DropWindow(id);
  const auto found = shown_.find(id);
  if (found == shown_.end()) {
    return;
  }
  Announce(worker::WindowGone{id});
  DropBuffers(found->second);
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

// Resolves the window's frame when something changed since the last, and
// gives its damage to both buffers.
void Worker::Prepare(WindowId id, Shown &shown) {
  const std::int64_t started = output_->Now();
  if (!shown.scene.WantsFrame(started)) {
    return;
  }
  // A window that moves, or whose caret blinks, gets a frame every 16 ms at
  // most (R46).
  const bool moving =
      shown.scene.Animating(started) || shown.scene.CaretDue(started);
  if (moving && started < shown.buffers.ReadyAt()) {
    return;
  }
  if (moving) {
    shown.buffers.Paced(started);
  }
  shown.buffers.Damage(
      shown.scene.Frame(started, Styled()).Intersect(shown.buffers.Size()));
  SendCursor(id, shown.scene);
  SendFieldFocus(shown.scene);
  SendTextViewports(shown.scene);
  SendBoxSizes(shown.scene);
  // The outbox is closed once the app is gone, so this sends it nothing then.
  for (const app::RowsWanted &wanted : shown.scene.TakeRowsWanted()) {
    ToApp(wanted);
  }
  for (const EndedMotion &ended : shown.scene.TakeEnded()) {
    trees_.EndAnimation(id, ended.node, ended.property);
  }
  shown.resolve_cost = std::max<std::int64_t>(output_->Now() - started, 0);
  shown.dirty = true;
}

// Draws the window into a free buffer and sends the frame, which lists the
// damage of the slot it drew into; false when no buffer is free.
bool Worker::Draw(WindowId id, Shown &shown) {
  Prepare(id, shown);
  if (!shown.dirty) {
    return true;
  }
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
  shown.scene.Draw(list, region);
  const BufferId buffer = shown.buffers.IdOf(*slot);
  output_->Draw(buffer, list, region);
  worker::Frame frame;
  frame.window = id;
  frame.buffer = buffer;
  for (const PixelRect &rect : region.Rects()) {
    frame.damage.push_back(
        {.x = rect.x, .y = rect.y, .width = rect.width, .height = rect.height});
  }
  frame.draw_time = DrawTime(started - shown.resolve_cost, output_->Now());
  shown.resolve_cost = 0;
  SendToCore(frame);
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
    if (!Draw(id, shown)) {
      waiting = true;
    }
  }
  if (sync_ && !waiting) {
    SendToCore(worker::Synced{*sync_});
    sync_.reset();
  }
}

std::optional<std::int64_t> Worker::NextDeadline() {
  // The outstanding ping's 5 seconds are the one timer an idle worker has.
  std::optional<std::int64_t> deadline =
      Earlier(Earlier(Earlier(pings_.Deadline(), menus_due_), ask_due_),
              trees_.MenuDeadline());
  if (Handshaking() || layouter_ == nullptr) {
    return deadline;
  }
  const std::int64_t now = output_->Now();
  for (const auto &entry : shown_) {
    deadline = Earlier(deadline, DueTime(entry.second, now));
  }
  return deadline;
}

// When the window next needs drawing: none for a window with no buffer to draw
// into, which waits for a release, not a time.
std::optional<std::int64_t> Worker::DueTime(const Shown &shown,
                                            std::int64_t now) {
  if (!shown.buffers.Pick()) {
    return std::nullopt;
  }
  if (shown.scene.Animating(now)) {
    return shown.buffers.ReadyAt();
  }
  if (const auto next = shown.scene.NextDeadline(now)) {
    // The caret changes or an indicator fades then, and no sooner than the
    // pace allows.
    return std::max(*next, shown.buffers.ReadyAt());
  }
  return std::nullopt;
}

void Worker::OnTime() {
  if (pings_.OnTime(output_->Now())) {
    Announce(worker::NotResponding{});
  }
  if (menus_due_ && *menus_due_ <= output_->Now()) {
    SendMenus();
  }
  if (ask_due_ && *ask_due_ <= output_->Now()) {
    AskMenusAgain();
  }
  for (auto &entry : shown_) {
    entry.second.scene.OnTime(output_->Now());
  }
  StepMenus();
  Flush();
  EndEvent();
}

// R43: the scroll steps of the menus whose pointer rests on an arrow row.
void Worker::StepMenus() {
  const std::vector<WindowId> stale = trees_.StepMenus(output_->Now());
  for (const WindowId window : stale) {
    if (trees_.RebuildMenu(window).has_value()) {
      Present(trees_.CommitMenu(window));
    }
  }
}

Styling Worker::Styled() {
  return {.theme = &theme_, .text = layouter_.get(), .unicode = text_};
}

// The theme or the scale changed: every window is laid out again.
void Worker::Restyle() {
  for (auto &entry : shown_) {
    entry.second.scene.Restyle();
  }
}

void Worker::SetVariant(Variant variant) {
  for (auto &entry : shown_) {
    entry.second.scene.SetVariant(variant);
  }
}

// Forgets a window whose message the encoder refused: it is not shown, the
// core never hears of it, and a pop-up menu's app is answered none.
void Worker::ForgetRefused(WindowId id) {
  shown_.erase(id);
  trees_.Discard(id);
  outbox_.DropWindow(id);
  if (pop_up_ == id) {
    pop_up_.reset();
    ToApp(app::PopUpAnswer{.pop_up = id, .item = 0});
  }
}

// Tells the core of one window again, with its buffers and a full frame.
// False when the encoder refused the window message.
bool Worker::ReshowWindow(WindowId id, Shown &shown, bool rescale) {
  const Window &window = *trees_.Committed(id);
  if (rescale) {
    DropBuffers(shown);
    shown.buffers = WindowBuffers(DeviceSize(shown));
    shown.dirty = false;
    shown.resolve_cost = 0;
  } else {
    DropAll(shown.buffers.ReleaseAll());
  }
  if (!Announce(Described(id, window, shown.width, shown.height))) {
    if (rescale) {
      DropBuffers(shown);
    }
    return false;
  }
  shown.scene.ForgetCursor();
  SendCursor(id, shown.scene);
  shown.scene.ForgetPresses(output_->Now(), Styled());
  SendTextPointers(shown.scene);
  SendBoxPointers(shown.scene);
  if (rescale && !MakeBuffers(id, shown)) {
    return true;
  }
  if (!rescale) {
    for (std::size_t slot = 0; slot < WindowBuffers::kSlots; ++slot) {
      AnnounceBuffer(shown.buffers.IdOf(slot), id);
    }
  }
  shown.buffers.Damage(Region(shown.buffers.Size()));
  shown.dirty = !Draw(id, shown);
  return true;
}

// A new core channel's handshake is done: every buffer is released, remade
// when the scale changed, and every window is told again with a full frame.
void Worker::Reshow(bool rescale) {
  for (auto next = shown_.begin(); next != shown_.end();) {
    const auto current = next++;
    if (!ReshowWindow(current->first, current->second, rescale)) {
      // The encoder refuses the window, as `Show` does when it can tell: it is
      // forgotten and the core never hears of it (debug-popup-kills-worker R7).
      ForgetRefused(current->first);
    }
  }
  if (app_gone_) {
    Announce(worker::AppGone{});
  }
  SendMenus();
  // A new core channel knows nothing of the mark.
  if (pings_.NotResponding()) {
    Announce(worker::NotResponding{});
  }
  Flush();
}

}  // namespace solibre::display
