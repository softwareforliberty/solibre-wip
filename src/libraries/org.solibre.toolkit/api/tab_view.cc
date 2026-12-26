// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/tab_view.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/display_text.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

constexpr std::size_t kMostTabs = 16;
constexpr std::size_t kMostTitleBytes = 32;
constexpr int kStripHeight = 32;
constexpr int kLineHeight = 2;
constexpr int kTabPadding = 12;

bool IsTitle(const std::string &title) {
  return !title.empty() && title.size() <= kMostTitleBytes &&
         detail::IsDisplayText(title);
}

}  // namespace

// One tab: its cell in the strip, its page in the area, and the parts the
// view restyles. The strip and the area own them.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct TabView::Tab {
  Column *cell = nullptr;
  Label *title = nullptr;
  Box *line = nullptr;
  Column *page = nullptr;
  Widget *content = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

TabView::TabView()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::TabViewLook())),
      strip_(std::make_unique<Row>()),
      rule_(std::make_unique<Separator>()),
      area_(std::make_unique<Column>()) {
  NameClass("TabView");
  [[maybe_unused]] const auto height =
      strip_->SetHeight(Length::Units(kStripHeight));
  [[maybe_unused]] const auto grown = area_->SetGrow(1);
  [[maybe_unused]] const auto stretched = area_->SetAlign(Align::kStretch);
  [[maybe_unused]] const auto first = detail::Parts::Join(*this, *strip_);
  [[maybe_unused]] const auto second = detail::Parts::Join(*this, *rule_);
  [[maybe_unused]] const auto third = detail::Parts::Join(*this, *area_);
}

TabView::~TabView() { LeaveParent(); }

std::expected<std::reference_wrapper<Widget>, Error> TabView::Place(
    const std::string &title, std::unique_ptr<Widget> content) {
  if (!IsTitle(title) || tabs_.size() >= kMostTabs) {
    return std::unexpected(Error::kOutOfRange);
  }
  auto tab = std::make_unique<Tab>();

  // The page holds the content, so a content that breaks a rule fails before
  // anything is in the view.
  auto page = std::make_unique<Column>();
  [[maybe_unused]] const auto grown = page->SetGrow(1);
  [[maybe_unused]] const auto stretched = page->SetAlign(Align::kStretch);
  const auto placed = page->Add(std::move(content));
  if (!placed) {
    return std::unexpected(placed.error());
  }
  tab->content = &placed->get();
  tab->page = page.get();

  auto cell = std::make_unique<Column>();
  [[maybe_unused]] const auto cell_align = cell->SetAlign(Align::kStretch);
  auto button = std::make_unique<Button>(title);
  [[maybe_unused]] const auto unfilled = button->SetFill("");
  [[maybe_unused]] const auto padded =
      button->SetPadding(Metric::Units(0), Metric::Units(kTabPadding),
                         Metric::Units(0), Metric::Units(kTabPadding));
  [[maybe_unused]] const auto button_grow = button->SetGrow(1);
  // Registered below, once the tab is in for good: a refused tab frees it.
  detail::NodeState &ring_node = detail::Parts::Node(*button).State();
  const std::size_t index = tabs_.size();
  button->OnClicked([this, index] { Click(index); });
  auto label = std::make_unique<Label>(title);
  [[maybe_unused]] const auto font = label->SetFont("font.body");
  tab->title = label.get();
  [[maybe_unused]] const auto content_set =
      button->SetContent(std::move(label));
  [[maybe_unused]] const auto added = cell->Add(std::move(button));
  auto line = std::make_unique<Box>();
  [[maybe_unused]] const auto line_height =
      line->SetHeight(Length::Units(kLineHeight));
  tab->line = line.get();
  [[maybe_unused]] const auto line_added = cell->Add(std::move(line));
  tab->cell = cell.get();

  if (const auto in_strip = strip_->Add(std::move(cell)); !in_strip) {
    return std::unexpected(in_strip.error());
  }
  Widget &shown = *tab->content;
  if (const auto in_area = area_->Add(std::move(page)); !in_area) {
    [[maybe_unused]] const auto undone = strip_->Remove(*tab->cell);
    return std::unexpected(in_area.error());
  }
  Node().AddFocusNode(ring_node);
  tabs_.push_back(std::move(tab));
  Show();
  return std::ref(shown);
}

std::expected<void, Error> TabView::SetSelected(std::size_t index) {
  if (index >= tabs_.size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  selected_ = index;
  Show();
  return {};
}

std::optional<std::size_t> TabView::Selected() const {
  if (tabs_.empty()) {
    return std::nullopt;
  }
  return selected_;
}

void TabView::OnSelected(std::function<void(std::size_t)> handler) {
  on_selected_ = std::move(handler);
}

void TabView::Show() {
  for (std::size_t index = 0; index < tabs_.size(); ++index) {
    const Tab &tab = *tabs_.at(index);
    const bool on = index == selected_;
    [[maybe_unused]] const auto color =
        tab.title->SetColour(on ? "text.title" : "text.secondary");
    [[maybe_unused]] const auto fill = tab.line->SetFill(on ? "accent" : "");
    [[maybe_unused]] const auto hidden = detail::Parts::Hide(*tab.page, !on);
  }
}

void TabView::Click(std::size_t index) {
  if (index == selected_) {
    return;
  }
  selected_ = index;
  Show();
  const auto handler = on_selected_;
  if (handler) {
    handler(index);
  }
}

}  // namespace solibre::toolkit
