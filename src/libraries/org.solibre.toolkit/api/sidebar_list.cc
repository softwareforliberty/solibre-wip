// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/sidebar_list.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/display_text.h"
#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/sidebar_rows.h"
#include "core/widget_node.h"
#include "parts.h"

// The numbers are the stock look of R1 and the limits of Limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::toolkit {

namespace {

constexpr std::size_t kMostRows = 512;
constexpr std::size_t kMostTitle = 255;
constexpr std::size_t kMostKeywords = 16;
constexpr std::size_t kMostKeyword = 64;
constexpr int kRowHeight = 28;
constexpr int kRowPadding = 8;
constexpr int kIconSide = 16;
constexpr int kIndent = 16;
constexpr int kListPadding = 8;
constexpr const char *kRowFill = "sidebar.item";
constexpr const char *kRowFillSelected = "sidebar.item.fill.selected";

using Kind = SidebarCoreRow::Kind;

bool TitleOk(const std::string &title) {
  return !title.empty() && title.size() <= kMostTitle &&
         detail::IsDisplayText(title);
}

bool IconOk(const std::optional<RowIcon> &icon) {
  if (!icon) {
    return true;
  }
  const auto *bundle = std::get_if<BundleIcon>(&icon->Source());
  return bundle == nullptr || !bundle->name.empty();
}

bool RowOk(const SidebarCoreRow &row) {
  return TitleOk(row.title) && IconOk(row.icon) &&
         row.keywords.size() <= kMostKeywords &&
         std::ranges::all_of(row.keywords, [](const std::string &word) {
           return !word.empty() && word.size() <= kMostKeyword;
         });
}

// A child needs a page row or a child row before it.
bool ChildrenFollowRows(const std::vector<SidebarCoreRow> &rows) {
  for (std::size_t each = 0; each < rows.size(); ++each) {
    if (rows.at(each).kind == Kind::kChild &&
        (each == 0 || rows.at(each - 1).kind == Kind::kHeader)) {
      return false;
    }
  }
  return true;
}

// The rows as the pure core takes them.
std::vector<detail::SidebarRowSpec> SpecsOf(
    const std::vector<SidebarCoreRow> &rows) {
  std::vector<detail::SidebarRowSpec> specs;
  specs.reserve(rows.size());
  for (const SidebarCoreRow &row : rows) {
    specs.push_back({static_cast<detail::SidebarRowKind>(row.kind), row.title,
                     row.keywords});
  }
  return specs;
}

// The icon of a row, which is left out when its file cannot be read
// (`kIconUnreadable`).
std::unique_ptr<Image> MakeIcon(Application &application, const RowIcon &icon) {
  auto image = std::make_unique<Image>(application);
  const auto *stock = std::get_if<StockIcon>(&icon.Source());
  const auto shown =
      stock != nullptr
          ? image->SetStockIcon(*stock, kIconSide)
          : image->SetIcon(application.BundleFolder().value_or(""),
                           std::get<BundleIcon>(icon.Source()).name, kIconSide);
  if (!shown) {
    return nullptr;
  }
  Ignore(image->SetShrink(0));
  return image;
}

// A button that is a row, in the look Files' sidebar had.
std::unique_ptr<Button> MakeLine(int padding) {
  auto button = std::make_unique<Button>("");
  Ignore(button->SetFill(kRowFill));
  Ignore(button->SetRadius(Metric::Units(6)));
  Ignore(button->SetHeight(Length::Units(kRowHeight)));
  Ignore(button->SetPadding(Metric::Units(0), Metric::Units(padding),
                            Metric::Units(0), Metric::Units(padding)));
  return button;
}

}  // namespace

// What one row is made of, which the list restyles.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct RowParts {
  Widget *root = nullptr;
  Button *main = nullptr;
  Button *arrow = nullptr;
  Image *arrow_icon = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

struct SidebarListCore::State {
  Application *application = nullptr;
  std::unique_ptr<ScrollView> scroll;
  Column *rows_column = nullptr;
  Widget *no_matches = nullptr;
  ParentClick click = ParentClick::kShowsPage;
  detail::SidebarRows rows;
  std::vector<SidebarCoreRow> specs;
  std::vector<RowParts> parts;
  std::function<void(std::size_t)> on_selected;
};

SidebarListCore::SidebarListCore(Application &application,
                                 const char *class_name)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      state_(std::make_unique<State>()) {
  NameClass(class_name);
  state_->application = &application;
  state_->scroll = std::make_unique<ScrollView>();
  Ignore(state_->scroll->SetGrow(1));
  Ignore(state_->scroll->SetAlignSelf(AlignSelf::kStretch));
  const auto inner = state_->scroll->SetContent(std::make_unique<Column>());
  if (inner) {
    state_->rows_column = &inner->get();
    Ignore(state_->rows_column->SetPadding(Metric::Units(kListPadding)));
    Ignore(state_->rows_column->SetAlign(Align::kStretch));
  }
  Ignore(detail::edit::SetFill(Node().State(), "sidebar.fill"));
  Ignore(detail::Parts::Join(*this, *state_->scroll));
  Node().SetFocusKeyTaker([this](const Key &key, detail::TimePoint /*now*/) {
    return TakeKey(key);
  });
}

SidebarListCore::~SidebarListCore() { LeaveParent(); }

namespace {

// What a row does, and whether it has children.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct RowActions {
  bool has_children = false;
  std::function<void()> click;
  std::function<void()> arrow;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A header: a column holding its title.
RowParts BuildHeader(Column &column, const std::string &title) {
  auto header = std::make_unique<Column>();
  Ignore(header->SetPadding(Metric::Units(12), Metric::Units(8),
                            Metric::Units(4), Metric::Units(8)));
  if (auto text = Label::Styled(title, "font.window.title", "text.secondary")) {
    Ignore(header->Add(std::move(*text)));
  }
  RowParts parts;
  const auto added = column.Add(std::move(header));
  parts.root = added ? &added->get() : nullptr;
  return parts;
}

// The arrow of a parent, which `line` holds first.
void AddArrow(Application &application, Row &line, const RowActions &actions,
              RowParts &parts) {
  auto arrow = MakeLine(kRowPadding / 2);
  auto chevron = std::make_unique<Image>(application);
  Ignore(chevron->SetStockIcon(StockIcon::kChevronRight, kIconSide));
  parts.arrow_icon = chevron.get();
  Ignore(arrow->SetContent(std::move(chevron)));
  arrow->OnClicked(actions.arrow);
  const auto placed = line.Add(std::move(arrow));
  parts.arrow = placed ? &placed->get() : nullptr;
}

// What a row button shows: its icon, when it has one that can be read, and its
// title on one line.
std::unique_ptr<Row> MakeContent(Application &application,
                                 const SidebarCoreRow &spec) {
  auto content = std::make_unique<Row>();
  Ignore(content->SetGrow(1));
  Ignore(content->SetGap(Metric::Units(kRowPadding)));
  Ignore(content->SetAlign(Align::kCentre));
  if (spec.icon) {
    if (auto icon = MakeIcon(application, *spec.icon)) {
      Ignore(content->Add(std::move(icon)));
    }
  }
  if (auto title = Label::Body(spec.title, "text.body")) {
    Ignore((*title)->SetMaxLines(1));
    Ignore((*title)->SetOverflow(Overflow::kEllipsis));
    Ignore(content->Add(std::move(*title)));
  }
  return content;
}

// Adds the row `spec` to `column`, and gives its parts.
RowParts BuildRow(Application &application, Column &column,
                  const SidebarCoreRow &spec, const RowActions &actions) {
  if (spec.kind == Kind::kHeader) {
    return BuildHeader(column, spec.title);
  }
  RowParts parts;
  auto line = std::make_unique<Row>();
  Ignore(line->SetAlign(Align::kCentre));
  if (spec.kind == Kind::kChild) {
    Ignore(line->SetPadding(Metric::Units(0), Metric::Units(0),
                            Metric::Units(0), Metric::Units(kIndent)));
  }
  if (actions.has_children) {
    AddArrow(application, *line, actions, parts);
  }
  auto button = MakeLine(kRowPadding);
  Ignore(button->SetGrow(1));
  Ignore(button->Widget::SetLabel(spec.title));
  Ignore(button->SetContent(MakeContent(application, spec)));
  button->OnClicked(actions.click);
  const auto main = line->Add(std::move(button));
  parts.main = main ? &main->get() : nullptr;
  const auto added = column.Add(std::move(line));
  parts.root = added ? &added->get() : nullptr;
  return parts;
}

// Draws the row at `place` as `rows` say.
void ShowRow(const RowParts &parts, const detail::SidebarRows &rows,
             const std::string &title, std::size_t place,
             std::optional<std::size_t> filled) {
  if (parts.root != nullptr) {
    Ignore(detail::Parts::Hide(*parts.root, !rows.Shown(place)));
  }
  if (parts.main != nullptr) {
    Ignore(parts.main->SetFill(filled == place ? kRowFillSelected : kRowFill));
  }
  if (parts.arrow != nullptr && parts.arrow_icon != nullptr) {
    const bool open = rows.Expanded(place);
    Ignore(parts.arrow->Widget::SetLabel((open ? "Collapse " : "Expand ") +
                                         title));
    Ignore(parts.arrow_icon->SetStockIcon(
        open ? StockIcon::kChevronDown : StockIcon::kChevronRight, kIconSide));
  }
}

}  // namespace

std::expected<void, Error> SidebarListCore::SetRows(
    std::vector<SidebarCoreRow> rows) {
  if (rows.size() > kMostRows || !std::ranges::all_of(rows, RowOk) ||
      !ChildrenFollowRows(rows)) {
    return std::unexpected(Error::kOutOfRange);
  }
  State &state = *state_;
  if (rows == state.specs) {
    // The rows are as they were: their nodes stay, and so does the scroll.
    state.rows.Set(SpecsOf(rows));
    Show();
    return {};
  }
  state.specs = std::move(rows);
  state.rows.Set(SpecsOf(state.specs));
  state.rows_column->Clear();
  state.no_matches = nullptr;
  state.parts.clear();
  state.parts.reserve(state.specs.size());
  for (std::size_t place = 0; place < state.specs.size(); ++place) {
    state.parts.push_back(BuildRow(
        *state.application, *state.rows_column, state.specs.at(place),
        {state.rows.HasChildren(place), [this, place] { ClickRow(place); },
         [this, place] { ToggleRow(place); }}));
  }
  auto none = std::make_unique<Column>();
  Ignore(none->SetPadding(Metric::Units(12), Metric::Units(8), Metric::Units(4),
                          Metric::Units(8)));
  if (auto text = Label::Styled("No matches", "font.body", "text.secondary")) {
    Ignore(none->Add(std::move(*text)));
  }
  if (const auto added = state.rows_column->Add(std::move(none))) {
    state.no_matches = &added->get();
  }
  Show();
  return {};
}

void SidebarListCore::Show() {
  const State &state = *state_;
  const auto filled = state.rows.Filled();
  for (std::size_t place = 0; place < state.parts.size(); ++place) {
    ShowRow(state.parts.at(place), state.rows, state.specs.at(place).title,
            place, filled);
  }
  if (state.no_matches != nullptr) {
    Ignore(detail::Parts::Hide(*state.no_matches, state.rows.Search().empty() ||
                                                      state.rows.AnyShown()));
  }
  // The one Tab stop of the list is the row with the focus ring.
  const auto ring = state.rows.Ring();
  const Widget *stop =
      ring && *ring < state.parts.size() ? state.parts.at(*ring).main : nullptr;
  Ignore(detail::Parts::SetFocusStop(*this, stop));
}

void SidebarListCore::SelectByKey(std::size_t place) {
  if (!state_->rows.Select(place)) {
    return;
  }
  Show();
  // A copy, as the handler may set another.
  if (const auto handler = state_->on_selected) {
    handler(place);
  }
}

void SidebarListCore::ClickRow(std::size_t place) {
  const State &state = *state_;
  if (state.click == ParentClick::kOnlyExpands &&
      state.rows.HasChildren(place)) {
    ToggleRow(place);
    return;
  }
  SelectByKey(place);
}

void SidebarListCore::ToggleRow(std::size_t place) {
  state_->rows.SetExpanded(place, !state_->rows.Expanded(place));
  Show();
}

// The keys of R4.
bool SidebarListCore::TakeKey(const Key &key) {
  using Pair = std::pair<std::uint32_t, detail::SidebarKey>;
  static constexpr std::array<Pair, 6> kKeys = {{
      {0xff52, detail::SidebarKey::kUp},
      {0xff54, detail::SidebarKey::kDown},
      {0xff50, detail::SidebarKey::kHome},
      {0xff57, detail::SidebarKey::kEnd},
      {0xff51, detail::SidebarKey::kLeft},
      {0xff53, detail::SidebarKey::kRight},
  }};
  State &state = *state_;
  const auto *found = std::ranges::find(
      kKeys, key.keysym, &std::pair<std::uint32_t, detail::SidebarKey>::first);
  if (!key.pressed || found == std::end(kKeys)) {
    return false;
  }
  if (const auto target = state.rows.Move(found->second)) {
    if (const Button *button = state.parts.at(*target).main) {
      detail::Parts::Focus(*button);
    }
    // A parent that only expands takes the ring, and no selection.
    const bool takes_selection = state.click != ParentClick::kOnlyExpands ||
                                 !state.rows.HasChildren(*target);
    if (takes_selection && state.rows.Selected() != target) {
      SelectByKey(*target);
    }
  }
  Show();
  return true;
}

std::expected<void, Error> SidebarListCore::SetSelectedPlace(
    std::optional<std::size_t> place) {
  if (!state_->rows.Select(place)) {
    return std::unexpected(Error::kOutOfRange);
  }
  Show();
  return {};
}

std::optional<std::size_t> SidebarListCore::SelectedPlace() const {
  return state_->rows.Selected();
}

void SidebarListCore::OnSelectedPlace(
    std::function<void(std::size_t)> handler) {
  state_->on_selected = std::move(handler);
}

std::expected<void, Error> SidebarListCore::SetExpandedPlace(std::size_t place,
                                                             bool expanded) {
  if (!state_->rows.HasChildren(place)) {
    return std::unexpected(Error::kOutOfRange);
  }
  state_->rows.SetExpanded(place, expanded);
  Show();
  return {};
}

std::optional<std::size_t> SidebarListCore::FirstMatchingPlace() const {
  return state_->rows.FirstMatching();
}

void SidebarListCore::SetParentClick(ParentClick click) {
  state_->click = click;
}

void SidebarListCore::SetSearchText(const std::string &text) {
  state_->rows.SetSearch(text);
  Show();
}

}  // namespace solibre::toolkit
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
