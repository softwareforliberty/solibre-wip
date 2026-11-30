#include "dock_view.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"
#include "view_support.h"

namespace solibre::desktop {

namespace {

// The sizes of Dock, in units: the root's padding and gap, a tile's side, its
// padding (which leaves the icon its 48 by 48) and its corners' radius.
constexpr int kDockPadding = 4;
constexpr int kDockGap = 4;
constexpr int kTileSide = 56;
constexpr int kTilePadding = 4;
constexpr int kTileRadius = 12;

// The fill role of a tile (R37): a tile with no background has the role that
// its hover and pressed states follow.
const char *FillOf(Background background) {
  switch (background) {
    case Background::kActive:
      return "dock.active";
    case Background::kRunning:
      return "dock.running";
    case Background::kNone:
      break;
  }
  return "dock.tile";
}

}  // namespace

DockView::DockView(toolkit::Application &application, toolkit::Desktop &desktop,
                   std::string own_bundle,
                   std::function<void(std::size_t)> pressed)
    : application_(&application),
      desktop_(&desktop),
      own_bundle_(std::move(own_bundle)),
      pressed_(std::move(pressed)) {}

bool DockView::Make(const DockModel &model) {
  if (window_ != nullptr) {
    Style(model);
    return true;
  }
  auto made = desktop_->CreateWindow(toolkit::DesktopWindowKind::kDock,
                                     {model.box.x, model.box.y},
                                     {model.box.width, model.box.height});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  made_at_ = model.box;
  const auto root = window_->SetContent(std::make_unique<toolkit::Row>());
  if (!root) {
    return false;
  }
  Ignore(root->get().SetFill("dock.fill"));
  Ignore(root->get().SetBorder("dock.border", 1));
  Ignore(root->get().SetPadding(Units(kDockPadding)));
  Ignore(root->get().SetGap(Units(kDockGap)));
  for (std::size_t each = 0; each < model.tiles.size(); ++each) {
    const Tile &tile = model.tiles[each];
    auto button = std::make_unique<toolkit::Button>("");
    Ignore(button->SetRadius(Units(kTileRadius)));
    Ignore(button->SetWidth(toolkit::Length::Units(kTileSide)));
    Ignore(button->SetHeight(toolkit::Length::Units(kTileSide)));
    Ignore(button->SetPadding(Units(kTilePadding), Units(kTilePadding),
                              Units(kTilePadding), Units(kTilePadding)));
    Ignore(button->SetLabel(tile.name));
    Ignore(button->SetContent(
        MakeIcon(*application_, tile.bundle, tile.icon, own_bundle_)));
    button->OnClicked([this, each] { pressed_(each); });
    if (const auto added = root->get().Add(std::move(button))) {
      tiles_.push_back(&added->get());
    }
  }
  Style(model);
  return true;
}

void DockView::Style(const DockModel &model) {
  for (std::size_t each = 0; each < tiles_.size() && each < model.tiles.size();
       ++each) {
    Ignore(tiles_[each]->SetFill(FillOf(model.tiles[each].background)));
  }
}

void DockView::Remove() {
  if (window_ != nullptr) {
    window_->Close();
  }
  window_ = nullptr;
  tiles_.clear();
}

}  // namespace solibre::desktop
