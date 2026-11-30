#include "bar_view.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/dock_model.h"
#include "view_support.h"

namespace solibre::desktop {

namespace {

// The titles are 27 high, above the bar's 1-unit line; each has 10 units of
// padding at both sides, and the first starts 8 units from the left.
constexpr int kTitleHeight = 27;
constexpr int kTitlePadding = 10;
constexpr int kBarPadding = 8;
constexpr int kLineHeight = 1;

// The fills of a title, and the roles of its text: the app menu's title, the
// second, is bold.
constexpr const char *kTitleFill = "menubar.title.fill";
constexpr const char *kOpenFill = "menubar.title.fill.open";
constexpr const char *kTitleFont = "font.menu";
constexpr const char *kAppTitleFont = "font.menu.app";
constexpr const char *kTitleColour = "menubar.text";
constexpr std::size_t kAppTitle = 1;

// A button of the bar: no corner, `kTitleHeight` high, its fill `fill`.
std::unique_ptr<toolkit::Button> MakeBarButton(const std::string &fill) {
  auto button = std::make_unique<toolkit::Button>("");
  Ignore(button->SetRadius(Units(0)));
  Ignore(button->SetHeight(toolkit::Length::Units(kTitleHeight)));
  Ignore(button->SetFill(fill));
  return button;
}

}  // namespace

BarView::BarView(toolkit::Desktop &desktop, Presses presses)
    : desktop_(&desktop), presses_(std::move(presses)) {}

bool BarView::Make(const BarModel &model) {
  if (window_ != nullptr) {
    return true;
  }
  auto made = desktop_->CreateWindow(toolkit::DesktopWindowKind::kBar,
                                     {model.box.x, model.box.y},
                                     {model.box.width, model.box.height});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  made_at_ = model.box;
  const auto root = window_->SetContent(std::make_unique<toolkit::Column>());
  if (!root) {
    return false;
  }
  Ignore(root->get().SetFill("menubar.fill"));
  Ignore(root->get().SetAlign(toolkit::Align::kStretch));
  auto row = root->get().Add(std::make_unique<toolkit::Row>());
  if (!row) {
    return false;
  }
  row_ = &row->get();
  Ignore(row_->SetHeight(toolkit::Length::Units(kTitleHeight)));
  Ignore(row_->SetPadding(Units(0), Units(0), Units(0), Units(kBarPadding)));
  Ignore(row_->SetAlign(toolkit::Align::kStart));
  const auto line = root->get().Add(std::make_unique<toolkit::Box>());
  if (line) {
    Ignore(line->get().SetHeight(toolkit::Length::Units(kLineHeight)));
    Ignore(line->get().SetFill("menubar.border"));
  }
  open_ = model.open;
  SetTitles(model.titles);
  return true;
}

void BarView::Remove() {
  if (window_ != nullptr) {
    window_->Close();
  }
  window_ = nullptr;
  row_ = nullptr;
  titles_.clear();
  shown_.reset();
}

void BarView::SetTitles(const std::vector<std::string> &titles) {
  if (row_ == nullptr || (shown_ && *shown_ == titles)) {
    return;
  }
  shown_ = titles;
  row_->Clear();
  titles_.clear();
  for (std::size_t each = 0; each < titles.size(); ++each) {
    auto button = MakeBarButton(kTitleFill);
    Ignore(button->SetPadding(Units(0), Units(kTitlePadding), Units(0),
                              Units(kTitlePadding)));
    Ignore(button->SetContent(
        MakeLabel(titles[each], each == kAppTitle ? kAppTitleFont : kTitleFont,
                  kTitleColour)));
    button->OnClicked([this, each] { presses_.title(each); });
    Ignore(button->OnHovered([this, each](bool inside) {
      if (inside) {
        presses_.hover(each);
      }
    }));
    if (const auto added = row_->Add(std::move(button))) {
      titles_.push_back(&added->get());
    }
  }
  // The rest of the bar is a plain button, which only reaches the desktop.
  auto rest = MakeBarButton("menubar.fill");
  Ignore(rest->SetGrow(1));
  rest->OnClicked([this] { presses_.bar(); });
  Ignore(row_->Add(std::move(rest)));
  Restyle();
}

void BarView::SetOpen(std::optional<std::size_t> open) {
  open_ = open;
  Restyle();
}

const toolkit::Widget *BarView::Title(std::size_t title) const {
  return title < titles_.size() ? titles_[title] : nullptr;
}

void BarView::Restyle() {
  for (std::size_t each = 0; each < titles_.size(); ++each) {
    Ignore(titles_[each]->SetFill(open_ == each ? kOpenFill : kTitleFill));
  }
}

}  // namespace solibre::desktop
