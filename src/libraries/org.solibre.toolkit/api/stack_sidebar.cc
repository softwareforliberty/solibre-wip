// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/stack_sidebar.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/page_stack.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/search_field.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/split_view.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/sidebar_rows.h"
#include "core/sidebar_table.h"
#include "core/widget_node.h"
#include "parts.h"
#include "sidebar_parts.h"
#include "split_view_access.h"

// The numbers are the stock look of R13 and R15.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::toolkit {

namespace {

constexpr int kRowPadding = 8;
constexpr int kFooterPadding = 8;
constexpr const char *kPaneFill = "sidebar.fill";

// The row of the list a child or page row stands for: a page, and a section
// of it for a child row.
// A plain value: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct RowKey {
  std::size_t page = 0;
  std::optional<std::size_t> section;

  bool operator==(const RowKey &) const = default;
};

// What the app gave for a section: its title and keywords, and what a click
// on its row scrolls.
struct ChildRow {
  std::string title;
  std::vector<std::string> keywords;
  ScrollView *view = nullptr;
  const Widget *target = nullptr;
};

// What the app gave for a page.
struct PageRow {
  std::string title;
  RowIcon icon;
  std::optional<std::string> header;
  std::vector<std::string> keywords;
  std::vector<ChildRow> children;
};

// A row of the footer: a page of the stack, or an action.
struct FooterRow {
  std::string title;
  std::optional<std::size_t> page;
  std::function<void()> action;
  Button *button = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

PageRow PageRowOf(SidebarPage page) {
  PageRow row{std::move(page.title),
              std::move(page.icon),
              std::move(page.header),
              std::move(page.keywords),
              {}};
  for (SidebarSection &section : page.children) {
    row.children.push_back({std::move(section.title),
                            std::move(section.keywords), &section.view,
                            &section.target});
  }
  return row;
}

}  // namespace

// What the stack sidebar is made of and holds, and what it does.
struct StackSidebar::State {
  State(StackSidebar &owner, Application &application, SplitView &split,
        PageStack &stack);

  // The rows the pages give, and the list that shows them, which the table
  // ties to the pages (R13, R14).
  [[nodiscard]] std::expected<void, Error> SetPage(std::size_t index,
                                                   SidebarPage page);
  [[nodiscard]] std::expected<void, Error> Rebuild(
      const std::vector<std::optional<PageRow>> &next);
  // The list's row was selected, as the user does.
  void Chosen(const RowKey &key);
  // The stack shows the page at `index`, which the list and the footer follow.
  void Followed(std::size_t index);
  // Enter in the search field.
  void SelectFirstMatching();

  // The footer (R15).
  [[nodiscard]] std::expected<void, Error> AddFooterRow(
      const std::string &title, const RowIcon &icon,
      std::optional<std::size_t> page, std::function<void()> action);
  void FooterClicked(std::size_t at);
  void StyleFooter();
  bool TakeFooterKey(const Key &key);
  void SetFooterStop();
  [[nodiscard]] bool IsFooterPage(std::size_t index) const;

  void SetSearch(bool on) const;

  // Plain values that the sidebar's methods read and set.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  StackSidebar *owner;
  Application *application;
  SplitView *split;
  PageStack *stack;
  std::vector<std::optional<PageRow>> pages;
  std::vector<FooterRow> footer;
  detail::SidebarTable table;
  detail::SidebarRows footer_rows;
  std::vector<std::unique_ptr<Widget>> parts;
  SidebarList<RowKey> *list = nullptr;
  SearchField *search = nullptr;
  Row *search_row = nullptr;
  Column *footer_column = nullptr;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

StackSidebar::State::State(StackSidebar &owner_in, Application &application_in,
                           SplitView &split_in, PageStack &stack_in)
    : owner(&owner_in),
      application(&application_in),
      split(&split_in),
      stack(&stack_in) {
  Ignore(detail::edit::SetFill(owner->Node().State(), kPaneFill));
  auto search_field = std::make_unique<SearchField>();
  Ignore(search_field->SetWidth(Length::Auto()));
  search_field->OnEdited(
      [this](const std::string &text) -> std::optional<std::string> {
        list->SetSearchText(text);
        return std::nullopt;
      });
  search_field->OnSubmitted([this] { SelectFirstMatching(); });
  search = search_field.get();
  auto bar = std::make_unique<Row>();
  Ignore(bar->SetPadding(Metric::Units(8), Metric::Units(kRowPadding),
                         Metric::Units(0), Metric::Units(kRowPadding)));
  Ignore(bar->SetShrink(0));
  Ignore(bar->Add(std::move(search_field)));
  search_row = bar.get();
  auto rows = std::make_unique<SidebarList<RowKey>>(application_in);
  Ignore(rows->SetGrow(1));
  Ignore(rows->SetAlignSelf(AlignSelf::kStretch));
  rows->OnSelected([this](const RowKey &key) { Chosen(key); });
  list = rows.get();
  auto foot = std::make_unique<Column>();
  Ignore(foot->SetAlign(Align::kStretch));
  Ignore(foot->SetShrink(0));
  footer_column = foot.get();
  detail::Parts::Node(*foot).SetFocusKeyTaker(
      [this](const Key &key, detail::TimePoint /*now*/) {
        return TakeFooterKey(key);
      });
  parts.push_back(std::move(bar));
  parts.push_back(std::move(rows));
  parts.push_back(std::move(foot));
  for (const auto &part : parts) {
    Ignore(detail::Parts::Join(*owner, *part));
  }
  SetSearch(false);
  Ignore(detail::Parts::Hide(*footer_column, true));
}

std::expected<void, Error> StackSidebar::State::SetPage(std::size_t index,
                                                        SidebarPage page) {
  if (index >= stack->Size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  std::vector<std::optional<PageRow>> next = pages;
  next.resize(std::max(next.size(), stack->Size()));
  next.at(index).emplace(PageRowOf(std::move(page)));
  if (const auto rebuilt = Rebuild(next); !rebuilt) {
    return rebuilt;
  }
  pages = std::move(next);
  return {};
}

// Shows `pages` as the list's rows and the table's, keeping the row selected
// that stands for the same page and section (R8); the pages and the table
// change only when the list takes the rows.
std::expected<void, Error> StackSidebar::State::Rebuild(
    const std::vector<std::optional<PageRow>> &next) {
  std::vector<std::optional<detail::TablePage>> table_pages(next.size());
  for (std::size_t index = 0; index < next.size(); ++index) {
    if (next.at(index)) {
      table_pages.at(index) = detail::TablePage{next.at(index)->header,
                                                next.at(index)->children.size(),
                                                !IsFooterPage(index)};
    }
  }
  detail::SidebarTable fresh;
  fresh.Build(table_pages);
  std::vector<SidebarEntry<RowKey>> entries;
  for (const detail::TableRow &row : fresh.Rows()) {
    if (row.kind == detail::TableRowKind::kHeader) {
      entries.emplace_back(SidebarHeader{row.header});
      continue;
    }
    const PageRow &page = *next.at(row.page);
    if (row.kind == detail::TableRowKind::kPage) {
      entries.emplace_back(SidebarRow<RowKey>{page.title,
                                              page.icon,
                                              RowKey{row.page, std::nullopt},
                                              page.keywords,
                                              {}});
      continue;
    }
    const ChildRow &child = page.children.at(*row.section);
    std::get<SidebarRow<RowKey>>(entries.back())
        .children.push_back(
            {child.title, RowKey{row.page, row.section}, child.keywords});
  }
  if (const auto set = list->SetRows(std::move(entries)); !set) {
    return set;
  }
  table = std::move(fresh);
  pages = next;
  Followed(stack->Shown());
  return {};
}

void StackSidebar::State::Chosen(const RowKey &key) {
  Ignore(stack->ShowByUser(key.page));
  const auto &page = pages.at(key.page);
  if (key.section && page && *key.section < page->children.size()) {
    const ChildRow &child = page->children.at(*key.section);
    if (child.view != nullptr && child.target != nullptr) {
      Ignore(child.view->ScrollTo(*child.target));
    }
  }
}

void StackSidebar::State::Followed(std::size_t index) {
  const auto selected = list->Selected();
  const bool child_of_shown =
      selected && selected->page == index && selected->section;
  if (!child_of_shown) {
    // A page with no row in the list, such as a footer page, selects none.
    Ignore(list->SetSelected(table.PlaceOf(index)
                                 ? std::optional<RowKey>(RowKey{index, {}})
                                 : std::nullopt));
  }
  StyleFooter();
}

void StackSidebar::State::SelectFirstMatching() {
  if (const auto first = list->FirstMatching()) {
    Ignore(list->SetSelected(first));
    Chosen(*first);
  }
}

bool StackSidebar::State::IsFooterPage(std::size_t index) const {
  return std::ranges::any_of(
      footer, [index](const FooterRow &row) { return row.page == index; });
}

std::expected<void, Error> StackSidebar::State::AddFooterRow(
    const std::string &title, const RowIcon &icon,
    std::optional<std::size_t> page, std::function<void()> action) {
  if (!detail::RowTitleOk(title) || !detail::RowIconOk(icon)) {
    return std::unexpected(Error::kOutOfRange);
  }
  auto button = detail::MakeRowButton(kRowPadding);
  Ignore(button->Widget::SetLabel(title));
  Ignore(button->SetContent(detail::MakeRowContent(*application, title, icon)));
  const std::size_t at = footer.size();
  button->OnClicked([this, at] { FooterClicked(at); });
  if (footer.empty()) {
    Ignore(footer_column->SetPadding(Metric::Units(kFooterPadding)));
    Ignore(footer_column->Add(std::make_unique<Separator>()));
    Ignore(detail::Parts::Hide(*footer_column, false));
  }
  const auto added = footer_column->Add(std::move(button));
  if (!added) {
    return std::unexpected(added.error());
  }
  footer.push_back({title, page, std::move(action), &added->get()});
  std::vector<detail::SidebarRowSpec> specs;
  specs.reserve(footer.size());
  for (const FooterRow &row : footer) {
    specs.push_back({detail::SidebarRowKind::kPage, row.title, {}});
  }
  footer_rows.Set(std::move(specs));
  SetFooterStop();
  if (page) {
    // The page leaves the list for the footer.
    Ignore(Rebuild(pages));
  }
  StyleFooter();
  return {};
}

void StackSidebar::State::FooterClicked(std::size_t at) {
  const FooterRow row = footer.at(at);
  if (row.page) {
    Ignore(stack->ShowByUser(*row.page));
  } else if (row.action) {
    row.action();
  }
}

void StackSidebar::State::StyleFooter() {
  for (const FooterRow &row : footer) {
    const bool shown = row.page && *row.page == stack->Shown();
    Ignore(row.button->SetFill(shown ? detail::kRowFillSelected
                                     : detail::kRowFill));
  }
}

// The footer is one Tab stop, on the row the ring is on (R15).
void StackSidebar::State::SetFooterStop() {
  const auto ring = footer_rows.Ring();
  Ignore(detail::Parts::SetFocusStop(
      *footer_column,
      ring && *ring < footer.size() ? footer.at(*ring).button : nullptr));
}

bool StackSidebar::State::TakeFooterKey(const Key &key) {
  const auto moved = detail::SidebarKeyOf(key);
  if (!moved || *moved == detail::SidebarKey::kLeft ||
      *moved == detail::SidebarKey::kRight) {
    return false;
  }
  if (const auto target = footer_rows.Move(*moved)) {
    detail::Parts::Focus(*footer.at(*target).button);
  }
  SetFooterStop();
  return true;
}

void StackSidebar::State::SetSearch(bool on) const {
  Ignore(detail::Parts::Hide(*search_row, !on));
  if (!on) {
    Ignore(search->SetText(""));
  }
}

StackSidebar::StackSidebar(Application &application, SplitView &split,
                           PageStack &stack)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      state_(std::make_unique<State>(*this, application, split, stack)) {
  NameClass("StackSidebar");
}

StackSidebar::~StackSidebar() {
  state_->stack->WatchShown(nullptr);
  LeaveParent();
}

std::expected<std::reference_wrapper<StackSidebar>, Error> StackSidebar::Attach(
    Application &application, SplitView &split, PageStack &stack) {
  if (detail::SplitViewAccess::IsAttached(split)) {
    return std::unexpected(Error::kNotPermitted);
  }
  std::unique_ptr<StackSidebar> made(
      new StackSidebar(application, split, stack));
  StackSidebar &sidebar = *made;
  const auto placed =
      detail::SplitViewAccess::PlaceSidebar(split, std::move(made));
  if (!placed) {
    return std::unexpected(placed.error());
  }
  detail::SplitViewAccess::MarkAttached(split);
  // The watchers are set only now the sidebar is placed, so a refused Attach
  // leaves none on freed memory.
  stack.WatchShown(
      [&sidebar](std::size_t index) { sidebar.state_->Followed(index); });
  return std::ref(sidebar);
}

std::expected<void, Error> StackSidebar::SetPage(std::size_t index,
                                                 SidebarPage page) {
  return state_->SetPage(index, std::move(page));
}

std::expected<void, Error> StackSidebar::AddFooterPage(std::size_t index) {
  State &state = *state_;
  if (index >= state.pages.size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  const auto &page = state.pages.at(index);
  if (!page) {
    return std::unexpected(Error::kOutOfRange);
  }
  return state.AddFooterRow(page->title, page->icon, index, nullptr);
}

std::expected<void, Error> StackSidebar::AddFooterAction(
    const std::string &title, const RowIcon &icon,
    std::function<void()> handler) {
  return state_->AddFooterRow(title, icon, std::nullopt, std::move(handler));
}

void StackSidebar::SetSearch(bool on) { state_->SetSearch(on); }

void StackSidebar::SetParentClick(ParentClick click) {
  state_->list->SetParentClick(click);
}

}  // namespace solibre::toolkit
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
