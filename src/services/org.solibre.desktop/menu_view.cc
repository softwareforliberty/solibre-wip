#include "menu_view.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/widget.h>

#include "core/menu_content.h"

namespace solibre::desktop {

using toolkit::Ignore;

namespace {

// The most bytes of a menu item's title, and of its shortcut text, that a
// pop-up menu takes (toolkit-parts R26).
constexpr std::size_t kMaxTitle = 64;
constexpr std::size_t kMaxShortcut = 16;

// A UTF-8 continuation byte.
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

// `text` cut to at most `most` bytes, at the start of a character.
std::string Cut(std::string text, std::size_t most) {
  if (text.size() <= most) {
    return text;
  }
  std::size_t end = most;
  while (end > 0 && (static_cast<unsigned char>(text[end]) &
                     kContinuationMask) == kContinuation) {
    --end;
  }
  text.resize(end);
  return text;
}

}  // namespace

MenuView::MenuView(toolkit::Application &application, toolkit::Desktop &desktop,
                   Presses presses)
    : application_(&application),
      desktop_(&desktop),
      presses_(std::move(presses)) {}

bool MenuView::Open(const toolkit::Widget &anchor, const Menu &menu) {
  Close();
  auto items = std::make_unique<Items>(*application_);
  const Items *self = items.get();
  items->OnAnswer(
      [this, self](std::optional<std::size_t> row) { Answer(self, row); });
  for (std::size_t row = 0; row < menu.items.size(); ++row) {
    const Item &item = menu.items[row];
    if (item.id == kSeparatorItem) {
      Ignore(items->AddSeparator());
      continue;
    }
    // An item the pop-up menu refuses is left out; the others keep their rows.
    if (items->AddItem(Cut(item.title, kMaxTitle),
                       Cut(item.shortcut, kMaxShortcut), row)) {
      const std::size_t entry = items->Core().Size() - 1;
      Ignore(items->SetEnabled(entry, item.enabled));
      if (item.checked) {
        Ignore(items->SetChecked(entry, *item.checked));
      }
    }
  }
  auto made = desktop_->CreateMenuWindow(anchor, items->Core());
  if (!made) {
    return false;
  }
  window_ = &made->get();
  open_ = std::move(items);
  return true;
}

void MenuView::Close() {
  if (window_ != nullptr) {
    window_->Close();
    window_ = nullptr;
  }
  if (open_) {
    closed_ = std::move(open_);
  }
}

void MenuView::Answer(const Items *asked, std::optional<std::size_t> row) {
  if (open_.get() != asked) {
    return;
  }
  if (row) {
    presses_.item(*row);
  } else {
    presses_.escape();
  }
}

}  // namespace solibre::desktop
