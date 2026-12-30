// The worker's pop-up menus (toolkit-parts R24 to R27): an app's pop-up, which
// the worker builds, answers and closes, and the picks and Escape of the
// desktop's `menu` windows, which it only reports.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "drawing/geometry.h"
#include "frame.h"
#include "layout.h"
#include "menu_list.h"
#include "pop_up_menu.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/menus.h"
#include "scene/rules.h"
#include "scene_tree.h"
#include "scroller.h"
#include "submenu_window.h"
#include "window_scene.h"
#include "worker.h"

namespace solibre::display {

namespace {

namespace app = protocol::app;

std::unexpected<std::string> Refused(scene::Rule rule) {
  return std::unexpected(std::string(scene::Describe(rule)));
}

// The menu of the submenu item `item` of `menu`, when it has one.
std::optional<PopUpMenu> SubmenuMenu(const PopUpMenu &menu,
                                     std::uint32_t item) {
  auto items = menu.SubmenuOf(item);
  if (!items) {
    return std::nullopt;
  }
  auto made = PopUpMenu::Make(*std::move(items));
  if (!made) {
    return std::nullopt;
  }
  return *std::move(made);
}

}  // namespace

// R14, R24, R26: the app's pop-up, below its anchor or at its point, of the
// owner it is shown in. A pop-up open already is closed first, answering none
// (R25); one whose owner has not the keyboard focus answers none at once.
std::expected<void, std::string> Worker::OnBeginPopUp(
    const app::OpenPopUp &open) {
  if (auto begun = popping_items_.Begin(kPopUpList, open.pop_up, open.count);
      !begun) {
    return begun;
  }
  popping_ = open;
  return {};
}

std::expected<void, std::string> Worker::OnPopUpBatch(
    const app::MenuItems &batch) {
  return popping_items_.Add(batch);
}

// The pop-up opens once its list is whole; one the memory can't hold is
// answered with none (R42).
std::expected<void, std::string> Worker::OnPopUpEnd(
    const app::MenuItemsEnd &end) {
  auto list = popping_items_.End(end);
  const auto open = std::exchange(popping_, std::nullopt);
  if (!list) {
    return std::unexpected(std::move(list.error()));
  }
  if (!*list) {
    // `popping_` is held while a list is gathered.
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
    ToApp(app::PopUpAnswer{.pop_up = open->pop_up, .item = 0});
    return {};
  }
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  return OnOpenPopUp(*open, **std::move(list));
}

std::expected<void, std::string> Worker::OnOpenPopUp(
    const app::OpenPopUp &open, std::vector<scene::MenuItemSpec> items) {
  if (const auto from = scene::CheckPopUpFrom(role_.Desktop()); !from) {
    return Refused(from.error());
  }
  auto menu = PopUpMenu::Make(std::move(items));
  if (!menu) {
    return Refused(menu.error());
  }
  const auto place = PopUpPlace(open);
  if (!place) {
    return std::unexpected(place.error());
  }
  // R43: a menu taller than the room from its top to the screen's bottom
  // scrolls.
  if (screen_height_ > 0) {
    menu->Fit(screen_height_ - place->second);
  }
  ClosePopUp(0);
  if (!focused_.contains(open.owner)) {
    ToApp(app::PopUpAnswer{.pop_up = open.pop_up, .item = 0});
    return {};
  }
  if (auto made = trees_.CreatePopUp(open.pop_up, open.owner, place->first,
                                     place->second, *std::move(menu));
      !made) {
    return made;
  }
  pop_up_ = open.pop_up;
  if (!Show(open.pop_up, *trees_.Committed(open.pop_up))) {
    // Its window was refused, so none was picked (debug-popup-kills-worker R7).
    pop_up_.reset();
    ToApp(app::PopUpAnswer{.pop_up = open.pop_up, .item = 0});
  }
  Flush();
  return {};
}

// Where the pop-up is, from its owner's content: the node's left at its
// bottom, or the point given. The owner is one of the app's shown normal
// windows, and the anchor a node of it, or the point is in its content.
std::expected<std::pair<int, int>, std::string> Worker::PopUpPlace(
    const app::OpenPopUp &open) {
  const Window *owner = trees_.Committed(open.owner);
  const auto shown = shown_.find(open.owner);
  const bool is_shown_normal_window =
      owner != nullptr && shown != shown_.end() &&
      owner->kind == app::WindowKind::kNormal && !owner->pop_up;
  if (const auto fits =
          scene::CheckOwner(role_.Desktop(), is_shown_normal_window);
      !fits) {
    return Refused(fits.error());
  }
  if (owner == nullptr || shown == shown_.end()) {
    return Refused(scene::Rule::kOwnerNotAWindow);
  }
  if (open.anchor < 0) {
    if (open.x >= owner->tree.Width() || open.y >= owner->tree.Height()) {
      return std::unexpected("a pop-up at a point outside its owner");
    }
    return std::pair{open.x, open.y};
  }
  return AnchorPlace(
      *owner, shown->second.scene, static_cast<NodeId>(open.anchor),
      open.beside,
      SizeD{.width = static_cast<double>(shown->second.width),
            .height = static_cast<double>(shown->second.height)});
}

// The bottom left of the anchor node in the owner's content, or 4 units after
// the trailing edge of the `beside` node with the top at the anchor's
// (toolkit-showcase R17); a node the owner has no box for is refused. A box
// of the layout is from its frame, not the content, so the last shown frame,
// which has the scrolls' offsets applied, gives the box when it holds the node.
std::expected<std::pair<int, int>, std::string> Worker::AnchorPlace(
    const Window &owner, const WindowScene &scene, NodeId anchor,
    std::int64_t beside, SizeD size) {
  const Layout laid = LayOut(owner.tree, size, theme_, *layouter_);
  const auto box_of = [&](NodeId id) -> std::optional<RectF> {
    for (const ResolvedNode &node : scene.Shown().nodes) {
      if (node.id == id) {
        return node.box;
      }
    }
    return laid.Box(id);
  };
  const auto box = box_of(anchor);
  if (const auto fits = scene::CheckAnchor(box.has_value()); !fits || !box) {
    return Refused(scene::Rule::kAnchorNotANode);
  }
  if (beside >= 0) {
    if (const auto strip = box_of(static_cast<NodeId>(beside))) {
      return std::pair{
          std::max(static_cast<int>(std::lround(strip->x + strip->width)) + 4,
                   0),
          std::max(static_cast<int>(std::lround(box->y)), 0)};
    }
  }
  // A widget above or left of the window's content, such as one scrolled out
  // of view, puts the pop-up at that edge: the protocol has no place below 0.
  return std::pair{
      std::max(static_cast<int>(std::lround(box->x)), 0),
      std::max(static_cast<int>(std::lround(box->y + box->height)), 0)};
}

// Closes the app's pop-up, which is open, and answers `answer` when given
// (R25). Nothing is said to an app that has gone.
void Worker::ClosePopUp(std::optional<std::uint32_t> answer) {
  if (!pop_up_) {
    return;
  }
  const WindowId id = *pop_up_;
  pop_up_.reset();
  trees_.Discard(id);
  Remove(id);
  if (answer && !app_gone_) {
    ToApp(app::PopUpAnswer{.pop_up = id, .item = *answer});
  }
  ExitWhenDone();
}

// What a menu window's pick, or its Escape, comes to (R25, R27): the app's own
// pop-up closes and answers; the desktop's menu answers, and the desktop closes
// it.
void Worker::AnswerMenu(WindowId window, std::uint32_t item) {
  if (pop_up_ == window) {
    ClosePopUp(item);
    Flush();
  } else if (!app_gone_) {
    // A pick in a submenu is answered for its menu, which the app knows (R36).
    const bool in_submenu = submenu_ && submenu_->window == window;
    ToApp(app::PopUpAnswer{.pop_up = in_submenu ? submenu_->menu : window,
                           .item = item});
  }
}

// A click on an enabled item's button picks it; every other event of a menu's
// window is the worker's own hover and press (R25).
void Worker::OnMenuRegion(WindowId window, const PopUpMenu &menu,
                          const app::Region &event) {
  if (event.kind != app::RegionKind::kClicked) {
    return;
  }
  if (const auto item = menu.Press(event.region)) {
    menu_pick_ = std::pair{window, *item};
  }
  if (const auto item = menu.OpensSubmenu(event.region)) {
    submenu_asked_ = std::pair{window, *item};
  }
}

// Answers the pick that the events taken came to, and opens the submenu they
// asked for, now that their scene is no longer in use.
void Worker::AnswerMenuPick() {
  if (const auto pick = std::exchange(menu_pick_, std::nullopt)) {
    AnswerMenu(pick->first, pick->second);
  }
  if (const auto asked = std::exchange(submenu_asked_, std::nullopt)) {
    OpenSubmenu(asked->first, asked->second);
  }
}

// R36: the submenu of a menu window's item opens beside the menu, level with
// the item, unless the item's submenu is open already.
void Worker::OpenSubmenu(WindowId window, std::uint32_t item) {
  if (SubmenuIsOpen(window, item)) {
    return;
  }
  const Window *menu_window = trees_.Committed(window);
  const PopUpMenu *menu = trees_.MenuOf(window);
  if (menu_window == nullptr || menu == nullptr ||
      menu_window->submenu_window == 0) {
    return;
  }
  auto made = SubmenuMenu(*menu, item);
  const auto top = menu->TopOf(item);
  if (!made || !top) {
    return;
  }
  const WindowId id = menu_window->submenu_window;
  const SubmenuBox box{.x = menu_window->x,
                       .y = menu_window->y,
                       .width = menu_window->tree.Width(),
                       .height = menu_window->tree.Height()};
  if (screen_height_ > 0) {
    made->Fit(screen_height_ - box.y - *top);
  }
  CloseSubmenu();
  if (!trees_.CreateSubmenu(id, window, *std::move(made))) {
    return;
  }
  ShowSubmenu(OpenSubmenuOf{.menu = window, .item = item, .window = id}, box,
              *top);
}

// Places the made submenu window beside its menu `box`, level with its item
// `top` below the menu's top, and shows it.
void Worker::ShowSubmenu(const OpenSubmenuOf &open, const SubmenuBox &box,
                         double top) {
  const SizeD content = ContentSize(*trees_.Committed(open.window));
  const SubmenuBox size{.x = 0,
                        .y = 0,
                        .width = static_cast<int>(std::ceil(content.width)),
                        .height = static_cast<int>(std::ceil(content.height))};
  const SubmenuBox placed = PlaceSubmenu(
      box, top, size,
      SubmenuBox{
          .x = 0, .y = 0, .width = screen_width_, .height = screen_height_});
  trees_.Fit(open.window, placed.x, placed.y, placed.width, placed.height);
  submenu_ = open;
  if (!Show(open.window, *trees_.Committed(open.window))) {
    submenu_.reset();
    return;
  }
  Flush();
}

void Worker::HoverMenuRow(const protocol::worker::Pointer &pointer) {
  constexpr double kPointerSteps = 256;
  const Window *window = trees_.Committed(pointer.window);
  const PopUpMenu *menu = trees_.MenuOf(pointer.window);
  if (pointer.kind != protocol::worker::PointerKind::kMotion ||
      window == nullptr || menu == nullptr || window->submenu_window == 0) {
    return;
  }
  const auto row = menu->RowAt(pointer.y / kPointerSteps);
  if (!row) {
    return;
  }
  if (row->opens_submenu) {
    OpenSubmenu(pointer.window, row->item);
  } else if (submenu_ && submenu_->menu == pointer.window) {
    CloseSubmenu();
  }
}

void Worker::CloseSubmenu() {
  if (const auto open = std::exchange(submenu_, std::nullopt)) {
    trees_.Discard(open->window);
    Remove(open->window);
  }
}

// R43: a wheel notch moves the items as far as it moves any other content, and
// a finger or touchpad scroll by its points.
void Worker::OnMenuScroll(PopUpMenu &menu,
                          const protocol::worker::Scroll &scroll) {
  constexpr double kPoints = 256;
  menu.Scroll(scroll.source == protocol::worker::ScrollSource::kWheel
                  ? scroll.dy / kWheelNotch * kWheelNotchUnits
                  : scroll.dy / kPoints);
  RebuildMenuIfStale(scroll.window);
}

void Worker::RebuildMenuIfStale(WindowId window) {
  const PopUpMenu *menu = trees_.MenuOf(window);
  if (menu == nullptr || !menu->Stale()) {
    return;
  }
  if (const auto built = trees_.RebuildMenu(window); !built) {
    return;
  }
  Present(trees_.CommitMenu(window));
}

// A key of a menu's window: Escape closes it, answering none; no other key goes
// to the app, which holds no widget of it (R25).
void Worker::OnMenuKey(const protocol::worker::Key &key) {
  if (key.pressed && PopUpMenu::Closes(key.keysym)) {
    AnswerMenu(key.window, 0);
  }
}

}  // namespace solibre::display
