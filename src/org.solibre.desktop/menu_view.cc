#include "menu_view.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

// jscpd:ignore-start (each view names the toolkit headers it uses)
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/menu_content.h"
#include "view_support.h"

namespace solibre::desktop {

namespace {

// The sizes of Menus, in units: the least width, the root's padding, an item's
// height and its padding at left and right, the gap between its title and its
// shortcut, a separator's height and its inset, and the line in it.
constexpr int kMenuMinWidth = 160;
constexpr int kMenuPadding = 4;
constexpr int kItemHeight = 24;
constexpr int kItemPadding = 12;
constexpr int kItemGap = 16;
constexpr int kSeparatorHeight = 9;
constexpr int kSeparatorInset = 8;
constexpr int kLineHeight = 1;

// The Escape key's keysym.
constexpr std::uint32_t kEscape = 0xff1b;

constexpr const char *kItemFont = "font.menu";
constexpr const char *kTextColour = "menu.text";
constexpr const char *kShortcutColour = "menu.shortcut";

// A separator: a line across the middle of its row.
void AddSeparator(toolkit::Column &menu) {
  const auto row = menu.Add(std::make_unique<toolkit::Column>());
  if (!row) {
    return;
  }
  Ignore(row->get().SetAlignSelf(toolkit::AlignSelf::kStretch));
  Ignore(row->get().SetAlign(toolkit::Align::kStretch));
  Ignore(row->get().SetHeight(toolkit::Length::Units(kSeparatorHeight)));
  Ignore(row->get().SetPadding(Units(kMenuPadding), Units(kSeparatorInset),
                               Units(kMenuPadding), Units(kSeparatorInset)));
  if (const auto line = row->get().Add(std::make_unique<toolkit::Box>())) {
    Ignore(line->get().SetAlignSelf(toolkit::AlignSelf::kStretch));
    Ignore(line->get().SetHeight(toolkit::Length::Units(kLineHeight)));
    Ignore(line->get().SetFill("menu.separator"));
  }
}

// An item's content: its title, and its shortcut at the far end when it has
// one.
std::unique_ptr<toolkit::Row> ItemContent(const Item &item) {
  auto content = std::make_unique<toolkit::Row>();
  Ignore(content->SetGrow(1));
  Ignore(content->SetJustify(toolkit::Justify::kSpaceBetween));
  Ignore(content->SetGap(Units(kItemGap)));
  Ignore(content->Add(MakeLabel(item.title, kItemFont, kTextColour)));
  if (!item.shortcut.empty()) {
    Ignore(content->Add(MakeLabel(item.shortcut, kItemFont, kShortcutColour)));
  }
  return content;
}

}  // namespace

MenuView::MenuView(toolkit::Desktop &desktop, Presses presses)
    : desktop_(&desktop), presses_(std::move(presses)) {}

bool MenuView::Open(const toolkit::Widget &anchor, const Menu &menu) {
  Close();
  auto made = desktop_->CreateMenuWindow(anchor);
  if (!made) {
    return false;
  }
  window_ = &made->get();
  window_->OnKey([this](const toolkit::Key &key) {
    if (key.pressed && key.keysym == kEscape) {
      presses_.escape();
    }
  });
  const auto root = window_->SetContent(std::make_unique<toolkit::Column>());
  if (!root) {
    return false;
  }
  // The window takes its size from its content, not the other way round.
  Ignore(root->get().SetGrow(0));
  Ignore(root->get().SetAlignSelf(toolkit::AlignSelf::kStart));
  Ignore(root->get().SetFill("menu.fill"));
  Ignore(root->get().SetBorder("menu.border", 1));
  Ignore(root->get().SetPadding(Units(kMenuPadding)));
  Ignore(root->get().SetMinSize({kMenuMinWidth, 0}));
  Ignore(root->get().SetAlign(toolkit::Align::kStart));
  for (std::size_t row = 0; row < menu.items.size(); ++row) {
    const Item &item = menu.items[row];
    if (item.id == kSeparatorItem) {
      AddSeparator(root->get());
      continue;
    }
    auto button = std::make_unique<toolkit::Button>("");
    Ignore(button->SetHeight(toolkit::Length::Units(kItemHeight)));
    Ignore(button->SetPadding(Units(0), Units(kItemPadding), Units(0),
                              Units(kItemPadding)));
    Ignore(button->SetRadius(Units(0)));
    Ignore(button->SetAlignSelf(toolkit::AlignSelf::kStretch));
    Ignore(button->SetFill("menu.item.fill"));
    Ignore(button->SetEnabled(item.enabled));
    Ignore(button->SetContent(ItemContent(item)));
    button->OnClicked([this, row] { presses_.item(row); });
    Ignore(root->get().Add(std::move(button)));
  }
  return true;
}

void MenuView::Close() {
  if (window_ != nullptr) {
    window_->Close();
    window_ = nullptr;
  }
}

}  // namespace solibre::desktop
