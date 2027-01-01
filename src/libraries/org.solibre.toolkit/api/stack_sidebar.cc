// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/stack_sidebar.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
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
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/search_field.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/split_view.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/sidebar_modes.h"
#include "core/sidebar_rows.h"
#include "core/sidebar_table.h"
#include "core/widget_node.h"
#include "parts.h"
#include "sidebar_parts.h"
#include "sidebar_strip.h"
#include "split_view_access.h"

// The numbers are the stock look of R13 and R15.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::toolkit {

namespace {

constexpr int kRowPadding = 8;
constexpr int kFooterPadding = 8;
constexpr int kModeButtonWidth = 40;
constexpr int kMenuButtonWidth = 32;
constexpr std::uint32_t kEscapeKeysym = 0xff1b;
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
  std::optional<RowIcon> icon;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The mode the app sets, as the pure modes take it, and back.
detail::SidebarModeSetting SettingOf(const SidebarMode &mode) {
  using Kind = SidebarMode::Kind;
  using Setting = detail::SidebarModeKind;
  switch (mode.GetKind()) {
    case Kind::kFull:
      return {.kind = Setting::kFull, .narrow = 0, .wide = 0};
    case Kind::kCompact:
      return {.kind = Setting::kCompact, .narrow = 0, .wide = 0};
    case Kind::kHidden:
      return {.kind = Setting::kHidden, .narrow = 0, .wide = 0};
    case Kind::kAuto:
      break;
  }
  return {.kind = Setting::kAuto,
          .narrow = mode.Narrow().value_or(0),
          .wide = mode.Wide().value_or(0)};
}

SidebarMode ModeOf(const detail::SidebarModeSetting &setting) {
  using Setting = detail::SidebarModeKind;
  switch (setting.kind) {
    case Setting::kFull:
      return SidebarMode::Full();
    case Setting::kCompact:
      return SidebarMode::Compact();
    case Setting::kHidden:
      return SidebarMode::Hidden();
    case Setting::kAuto:
      break;
  }
  return SidebarMode::Auto(setting.narrow, setting.wide);
}

PageRow PageRowOf(SidebarPage page) {
  PageRow row{.title = std::move(page.title),
              .icon = std::move(page.icon),
              .header = std::move(page.header),
              .keywords = std::move(page.keywords),
              .children = {}};
  for (SidebarSection &section : page.children) {
    row.children.push_back({.title = std::move(section.title),
                            .keywords = std::move(section.keywords),
                            .view = &section.view,
                            .target = &section.target});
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

  void SetSearch(bool on);

  // The mode (R21), and what it shows (R17).
  [[nodiscard]] std::expected<void, Error> SetMode(const SidebarMode &mode);
  using PressFn = detail::SidebarPress (detail::SidebarModes::*)();
  void Sync(std::optional<detail::SidebarOpener> closed = std::nullopt);
  void FocusOpened(std::optional<detail::SidebarOpener> opener) const;
  void FocusOpener(detail::SidebarOpener opener) const;
  void Press(PressFn press);
  void Tell(detail::SidebarPaneMode pane) const;
  void CloseOverlay();
  void Wire();
  void Unwire();
  std::unique_ptr<Row> MakeModeRow();
  bool TakeEscape(const Key &key);
  // The strip's rows changed. It is made only while the pane is compact, so
  // that a sidebar that isn't compact spends none of a turn's changes on it
  // (slider-follow-ups R35).
  void StripChanged();
  void RefreshStrip();
  void StyleStrip() const;
  void StripClicked(const detail::StripRow &row, const Widget &button);
  void Pick(const RowKey &key);
  void ShowChildren(std::size_t page_index, const Widget &anchor);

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
  Column *strip_column = nullptr;
  std::unique_ptr<detail::SidebarStrip> strip;
  bool search_on = false;
  // Whether the strip's buttons are behind the rows.
  bool strip_stale = false;
  bool wired = false;
  bool overlaid = false;
  Row *mode_row = nullptr;
  Button *mode_button = nullptr;
  Button *menu_button = nullptr;
  ParentClick parent_click = ParentClick::kShowsPage;
  std::unique_ptr<PopUpMenu<RowKey>> menu;
  detail::SidebarModes modes;
  std::function<void(SidebarMode)> on_mode;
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
  Ignore(search_field->SetGrow(1));
  // The sidebar's search never takes the window's first focus from its page.
  search_field->SetFirstFocus(false);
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
  Ignore(bar->SetAlignSelf(AlignSelf::kStretch));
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
  auto icons = std::make_unique<Column>();
  Ignore(icons->SetGrow(1));
  strip_column = icons.get();
  strip =
      std::make_unique<detail::SidebarStrip>(application_in, *icons, *owner);
  detail::Parts::Node(*owner).SetFocusKeyTaker(
      [this](const Key &key, detail::TimePoint /*now*/) {
        return TakeEscape(key);
      });
  parts.push_back(MakeModeRow());
  parts.push_back(std::move(bar));
  parts.push_back(std::move(rows));
  parts.push_back(std::move(icons));
  parts.push_back(std::move(foot));
  for (const auto &part : parts) {
    Ignore(detail::Parts::Join(*owner, *part));
  }
  SetSearch(false);
  Ignore(detail::Parts::Hide(*footer_column, true));
  Ignore(detail::Parts::Hide(*strip_column, true));
}

// The row above the list that holds the mode button (R18).
std::unique_ptr<Row> StackSidebar::State::MakeModeRow() {
  auto toggle = detail::MakeIconButton(
      *application, RowIcon::Stock(StockIcon::kSidebar), kModeButtonWidth);
  Ignore(toggle->Widget::SetLabel("Sidebar"));
  toggle->OnClicked([this] { Press(&detail::SidebarModes::PressModeButton); });
  mode_button = toggle.get();
  auto toggle_row = std::make_unique<Row>();
  Ignore(toggle_row->SetPadding(Metric::Units(4), Metric::Units(kRowPadding),
                                Metric::Units(0), Metric::Units(kRowPadding)));
  Ignore(toggle_row->SetShrink(0));
  Ignore(toggle_row->Add(std::move(toggle)));
  mode_row = toggle_row.get();
  return toggle_row;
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
    if (const std::optional<PageRow> &shown = next.at(index)) {
      table_pages.at(index) =
          detail::TablePage{.header = shown->header,
                            .children = shown->children.size(),
                            .listed = !IsFooterPage(index)};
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
    // The table makes rows only of the pages shown, and a section's row
    // names its section, so neither optional below is empty.
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
    const PageRow &page = *next.at(row.page);
    if (row.kind == detail::TableRowKind::kPage) {
      entries.emplace_back(SidebarRow<RowKey>{
          .title = page.title,
          .icon = page.icon,
          .value = RowKey{.page = row.page, .section = std::nullopt},
          .keywords = page.keywords,
          .children = {}});
      continue;
    }
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
    const ChildRow &child = page.children.at(*row.section);
    std::get<SidebarRow<RowKey>>(entries.back())
        .children.push_back(
            {.title = child.title,
             .value = RowKey{.page = row.page, .section = row.section},
             .keywords = child.keywords});
  }
  if (const auto set = list->SetRows(std::move(entries)); !set) {
    return set;
  }
  table = std::move(fresh);
  pages = next;
  Followed(stack->Shown());
  StripChanged();
  return {};
}

void StackSidebar::State::StripChanged() {
  strip_stale = true;
  RefreshStrip();
}

// Gives the strip of a compact pane a button for each page row of the table,
// if the rows have changed since it was last made.
void StackSidebar::State::RefreshStrip() {
  if (!strip_stale || modes.Look().pane != detail::SidebarPaneMode::kCompact) {
    return;
  }
  strip_stale = false;
  std::vector<detail::StripRow> rows;
  if (search_on) {
    rows.push_back({.kind = detail::StripKind::kSearch,
                    .title = "Search",
                    .icon = RowIcon::Stock(StockIcon::kSearch),
                    .index = 0});
  }
  for (const detail::TableRow &row : table.Rows()) {
    if (row.kind == detail::TableRowKind::kHeader) {
      rows.push_back({.kind = detail::StripKind::kSeparator,
                      .title = "",
                      .icon = std::nullopt,
                      .index = 0});
      continue;
    }
    const auto &page = pages.at(row.page);
    if (row.kind == detail::TableRowKind::kPage && page) {
      rows.push_back({.kind = detail::StripKind::kPage,
                      .title = page->title,
                      .icon = page->icon,
                      .index = row.page});
    }
  }
  if (!footer.empty()) {
    rows.push_back({.kind = detail::StripKind::kSeparator,
                    .title = "",
                    .icon = std::nullopt,
                    .index = 0});
  }
  for (std::size_t at = 0; at < footer.size(); ++at) {
    rows.push_back({.kind = detail::StripKind::kFooter,
                    .title = footer.at(at).title,
                    .icon = footer.at(at).icon,
                    .index = at});
  }
  strip->Set(rows, [this](const detail::StripRow &row, const Widget &button) {
    StripClicked(row, button);
  });
  StyleStrip();
}

// The icon of the page the stack shows is filled.
void StackSidebar::State::StyleStrip() const {
  strip->Fill([this](const detail::StripRow &row) {
    return (row.kind == detail::StripKind::kPage ||
            (row.kind == detail::StripKind::kFooter &&
             footer.at(row.index).page)) &&
           (row.kind == detail::StripKind::kPage
                ? row.index
                : *footer.at(row.index).page) == stack->Shown();
  });
}

// Selects the row as a click on it in the list does.
void StackSidebar::State::Pick(const RowKey &key) {
  Ignore(list->SetSelected(key));
  Chosen(key);
}

// Opens the pop-up of a parent's rows beside the strip: its own title and a
// line when a click on it shows its page, then its children, the selected one
// checked (R17); a pick selects that row.
void StackSidebar::State::ShowChildren(std::size_t page_index,
                                       const Widget &anchor) {
  const auto &found = pages.at(page_index);
  if (!found) {
    return;
  }
  const PageRow &page = *found;
  const auto selected = list->Selected();
  auto next = std::make_unique<PopUpMenu<RowKey>>(*application);
  const auto add = [&](const std::string &title,
                       const std::optional<std::size_t> section) {
    const RowKey key{.page = page_index, .section = section};
    Ignore(next->AddItem(title, "", key));
    if (selected && selected->page == key.page &&
        selected->section == key.section) {
      Ignore(next->SetChecked(next->Core().Size() - 1, true));
    }
  };
  if (parent_click == ParentClick::kShowsPage) {
    add(page.title, std::nullopt);
    Ignore(next->AddSeparator());
  }
  for (std::size_t at = 0; at < page.children.size(); ++at) {
    add(page.children.at(at).title, at);
  }
  next->OnAnswer([this](const std::optional<RowKey> &key) {
    if (key) {
      Pick(*key);
    }
  });
  menu = std::move(next);
  Ignore(menu->Core().ShowBeside(anchor, *owner));
}

// A click on a button of the strip acts as one on the row it stands for.
void StackSidebar::State::StripClicked(const detail::StripRow &row,
                                       const Widget &button) {
  switch (row.kind) {
    case detail::StripKind::kFooter:
      FooterClicked(row.index);
      break;
    case detail::StripKind::kPage:
      if (const auto &page = pages.at(row.index);
          page && page->children.empty()) {
        Pick(RowKey{.page = row.index, .section = std::nullopt});
      } else {
        ShowChildren(row.index, button);
      }
      break;
    case detail::StripKind::kSearch:
      Press(&detail::SidebarModes::PressSearchButton);
      break;
    case detail::StripKind::kSeparator:
      break;
  }
}

// Shows what the mode says: the list, or the strip in a pane of its width.
// `closed` is what opened the overlay if it was open before what changed.
void StackSidebar::State::Sync(std::optional<detail::SidebarOpener> closed) {
  const detail::SidebarModeLook look = modes.Look();
  const bool compact = look.pane == detail::SidebarPaneMode::kCompact;
  const bool listed =
      look.pane == detail::SidebarPaneMode::kFull || look.overlay;
  // Before anything shows the strip or gives its search button the focus.
  RefreshStrip();
  Ignore(detail::Parts::Hide(*mode_row, !look.mode_button));
  Ignore(detail::Parts::Hide(*strip_column, !compact || look.overlay));
  Ignore(detail::Parts::Hide(*list, !listed));
  Ignore(detail::Parts::Hide(*footer_column, !listed || footer.empty()));
  Ignore(detail::Parts::Hide(*search_row, !listed || !search_on));
  detail::SplitViewAccess::Collapse(
      *split, look.pane == detail::SidebarPaneMode::kHidden);
  detail::SplitViewAccess::FixPaneWidth(
      *split, compact ? std::optional<int>(detail::kStripWidth) : std::nullopt);
  if (wired) {
    detail::SplitViewAccess::ShowContentBar(*split, look.menu_button);
  }
  if (look.overlay != overlaid) {
    overlaid = look.overlay;
    detail::SplitViewAccess::SetOverlaid(*split, overlaid);
    if (overlaid) {
      FocusOpened(modes.OverlayOpener());
    } else if (closed) {
      FocusOpener(*closed);
    }
  }
}

// Gives the focus to the search field or to the list of an overlay just opened.
void StackSidebar::State::FocusOpened(
    std::optional<detail::SidebarOpener> opener) const {
  if (opener == detail::SidebarOpener::kSearchButton) {
    search->Focus();
  } else {
    detail::Parts::Focus(*list);
  }
}

// Gives the focus back to what opened the overlay that closed.
void StackSidebar::State::FocusOpener(detail::SidebarOpener opener) const {
  switch (opener) {
    case detail::SidebarOpener::kModeButton:
      detail::Parts::Focus(*mode_button);
      break;
    case detail::SidebarOpener::kSearchButton:
      if (const Widget *button = strip->SearchButton()) {
        detail::Parts::Focus(*button);
      }
      break;
    case detail::SidebarOpener::kMenuButton:
      if (menu_button != nullptr) {
        detail::Parts::Focus(*menu_button);
      }
      break;
  }
}

// A press of a button, which the modes answer with what to tell and focus.
void StackSidebar::State::Press(PressFn press) {
  const auto before = modes.OverlayOpener();
  const detail::SidebarPress pressed = (modes.*press)();
  Sync(before);
  if (pressed.tell) {
    Tell(*pressed.tell);
  }
  if (pressed.focus_search) {
    search->Focus();
  }
}

// Tells the app's handler the mode the pane shows now.
void StackSidebar::State::Tell(detail::SidebarPaneMode pane) const {
  const auto handler = on_mode;
  if (!handler) {
    return;
  }
  switch (pane) {
    case detail::SidebarPaneMode::kFull:
      handler(SidebarMode::Full());
      break;
    case detail::SidebarPaneMode::kCompact:
      handler(SidebarMode::Compact());
      break;
    case detail::SidebarPaneMode::kHidden:
      handler(SidebarMode::Hidden());
      break;
  }
}

// Closes the overlay when one is open: a row, an action, Escape or a click
// outside it does.
void StackSidebar::State::CloseOverlay() {
  if (modes.OverlayOpener()) {
    Sync(modes.CloseOverlay());
  }
}

// Puts the content bar's menu button and the watchers of the split view in
// place, once the sidebar is placed in it.
void StackSidebar::State::Wire() {
  auto bar = std::make_unique<Row>();
  Ignore(bar->SetPadding(Metric::Units(4), Metric::Units(kRowPadding),
                         Metric::Units(4), Metric::Units(kRowPadding)));
  auto button = detail::MakeIconButton(
      *application, RowIcon::Stock(StockIcon::kMenu), kMenuButtonWidth);
  Ignore(button->Widget::SetLabel("Menu"));
  button->OnClicked([this] { Press(&detail::SidebarModes::PressMenuButton); });
  menu_button = button.get();
  Ignore(bar->Add(std::move(button)));
  Ignore(detail::SplitViewAccess::SetContentBar(*split, std::move(bar)));
  detail::SplitViewAccess::WatchWidth(
      *split, [this](int width) { Sync(modes.SetWidth(width)); });
  detail::SplitViewAccess::WatchOverlayDismissed(*split,
                                                 [this] { CloseOverlay(); });
  wired = true;
  Sync();
}

// Takes the watchers and the content bar away, before the split view outlives
// the sidebar.
void StackSidebar::State::Unwire() {
  if (!wired) {
    return;
  }
  wired = false;
  detail::SplitViewAccess::WatchWidth(*split, nullptr);
  detail::SplitViewAccess::WatchOverlayDismissed(*split, nullptr);
  Ignore(detail::SplitViewAccess::SetContentBar(*split, nullptr));
}

// Escape closes the overlay, unless it is the search field's, which holds
// text that it empties first.
bool StackSidebar::State::TakeEscape(const Key &key) {
  if (!key.pressed || key.keysym != kEscapeKeysym || !modes.OverlayOpener()) {
    return false;
  }
  if (search->HasFocus() && !search->Text().empty()) {
    return false;
  }
  CloseOverlay();
  return true;
}

void StackSidebar::State::Chosen(const RowKey &key) {
  CloseOverlay();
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
    Ignore(list->SetSelected(
        table.PlaceOf(index)
            ? std::optional<RowKey>(RowKey{.page = index, .section = {}})
            : std::nullopt));
  }
  StyleFooter();
  StyleStrip();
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
  }
  const auto added = footer_column->Add(std::move(button));
  if (!added) {
    return std::unexpected(added.error());
  }
  footer.push_back({.title = title,
                    .page = page,
                    .action = std::move(action),
                    .button = &added->get(),
                    .icon = icon});
  std::vector<detail::SidebarRowSpec> specs;
  specs.reserve(footer.size());
  for (const FooterRow &row : footer) {
    specs.push_back({.kind = detail::SidebarRowKind::kPage,
                     .title = row.title,
                     .keywords = {}});
  }
  footer_rows.Set(std::move(specs));
  SetFooterStop();
  if (page) {
    // The page leaves the list for the footer.
    Ignore(Rebuild(pages));
  }
  StyleFooter();
  StripChanged();
  Sync();
  return {};
}

void StackSidebar::State::FooterClicked(std::size_t at) {
  const FooterRow row = footer.at(at);
  CloseOverlay();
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

void StackSidebar::State::SetSearch(bool on) {
  search_on = on;
  if (!on) {
    // `SetText` tells no handler, so the list is told here.
    Ignore(search->SetText(""));
    list->SetSearchText("");
  }
  StripChanged();
  Sync();
}

std::expected<void, Error> StackSidebar::State::SetMode(
    const SidebarMode &mode) {
  const auto before = modes.OverlayOpener();
  if (!modes.Set(SettingOf(mode))) {
    return std::unexpected(Error::kOutOfRange);
  }
  Sync(before);
  return {};
}

StackSidebar::StackSidebar(Application &application, SplitView &split,
                           PageStack &stack)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      state_(std::make_unique<State>(*this, application, split, stack)) {
  NameClass("StackSidebar");
}

StackSidebar::~StackSidebar() {
  state_->Unwire();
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
  sidebar.state_->Wire();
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
  state_->parent_click = click;
  state_->list->SetParentClick(click);
}

std::expected<void, Error> StackSidebar::SetMode(const SidebarMode &mode) {
  return state_->SetMode(mode);
}

SidebarMode StackSidebar::Mode() const {
  return ModeOf(state_->modes.Setting());
}

void StackSidebar::OnModeChanged(std::function<void(SidebarMode)> handler) {
  state_->on_mode = std::move(handler);
}

}  // namespace solibre::toolkit
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
