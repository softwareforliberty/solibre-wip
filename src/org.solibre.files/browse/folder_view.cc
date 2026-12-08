#include "folder_view.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/list.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/browser.h"
#include "core/files_ports.h"
#include "core/listing.h"

// The sizes and names are the spec's Files window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

using toolkit::Align;
using toolkit::Length;
using toolkit::Metric;
using toolkit::TextAlign;

constexpr int kSidebarWidth = 168;
constexpr int kSidebarPadding = 8;
constexpr int kPlaceHeight = 28;
constexpr int kPlaceRadius = 6;
constexpr int kRowHeight = 28;
constexpr int kKindWidth = 96;
constexpr int kSizeWidth = 88;
constexpr int kIconSide = 16;
constexpr int kGap = 8;
// A row's button is inside the list's row box, which pads 8 at each side;
// the header row lines up its columns with the button's content.
constexpr int kRowBoxPadding = 8;
constexpr int kRowButtonPadding = 8;
constexpr int kMessagePadding = 16;

constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kReturn = 0xff0d;

constexpr const char *kBody = "text.body";
constexpr const char *kSecondary = "text.secondary";
constexpr const char *kPlaceFill = "sidebar.item";
constexpr const char *kPlaceFillShown = "sidebar.item.fill.selected";
constexpr const char *kRowFill = "list.row.fill";
constexpr const char *kRowFillSelected = "list.row.fill.selected";
constexpr const char *kRowTextSelected = "list.row.text.selected";

// What a toolkit call that can fail gave, when the view goes on whatever it
// says: every value set here is the spec's own.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

Metric Units(int units) { return Metric::Units(units); }

// A label of `text` in the body font and a colour of the theme.
std::unique_ptr<toolkit::Label> MakeText(const std::string &text,
                                         const char *colour) {
  auto label = std::make_unique<toolkit::Label>(text);
  Ignore(label->SetFont("font.body"));
  Ignore(label->SetColour(colour));
  return label;
}

// A text of a fixed width, which ends at the right.
std::unique_ptr<toolkit::Label> MakeColumnText(const std::string &text,
                                               const char *colour, int width) {
  auto label = MakeText(text, colour);
  Ignore(label->SetWidth(Length::Units(width)));
  Ignore(label->SetShrink(0));
  Ignore(label->SetAlign(TextAlign::kEnd));
  return label;
}

// The name, which takes the rest of the row and ends in an ellipsis.
std::unique_ptr<toolkit::Label> MakeNameText(const std::string &text,
                                             const char *colour) {
  auto label = MakeText(text, colour);
  Ignore(label->SetOverflow(toolkit::Overflow::kEllipsis));
  Ignore(label->SetGrow(1));
  Ignore(label->SetMinSize({0, 0}));
  return label;
}

// An icon of the folder `icons`, 16 units.
std::unique_ptr<toolkit::Image> MakeIcon(toolkit::Application &application,
                                         const std::string &icons,
                                         const char *name) {
  auto image = std::make_unique<toolkit::Image>(application);
  Ignore(image->SetIcon(icons, name, kIconSide));
  Ignore(image->SetShrink(0));
  return image;
}

// The row that is a button's content: its parts side by side, centred.
std::unique_ptr<toolkit::Row> MakeContent() {
  auto content = std::make_unique<toolkit::Row>();
  Ignore(content->SetGrow(1));
  Ignore(content->SetGap(Units(kGap)));
  Ignore(content->SetAlign(Align::kCentre));
  return content;
}

// A button that is a row of the list or an item of the sidebar.
std::unique_ptr<toolkit::Button> MakeLine(const char *fill, int radius,
                                          int padding) {
  auto button = std::make_unique<toolkit::Button>("");
  Ignore(button->SetFill(fill));
  Ignore(button->SetRadius(Units(radius)));
  Ignore(button->SetHeight(Length::Units(kPlaceHeight)));
  Ignore(
      button->SetPadding(Units(0), Units(padding), Units(0), Units(padding)));
  return button;
}

}  // namespace

FolderView::FolderView(toolkit::Application &application, Browser &browser,
                       std::string icons)
    : application_(&application),
      browser_(&browser),
      icons_(std::move(icons)) {}

bool FolderView::Build(toolkit::Container &root) {
  BuildSidebar(root);
  auto main = root.Add(std::make_unique<toolkit::Column>());
  if (!main) {
    return false;
  }
  main_ = &main->get();
  Ignore(main_->SetGrow(1));
  Ignore(main_->SetAlign(Align::kStretch));
  Ignore(main_->SetFill("card.fill"));
  return true;
}

// The seven places, each a button of the `folder` icon and the place's name.
void FolderView::BuildSidebar(toolkit::Container &root) {
  auto sidebar = root.Add(std::make_unique<toolkit::Column>());
  if (!sidebar) {
    return;
  }
  toolkit::Column &column = sidebar->get();
  Ignore(column.SetWidth(Length::Units(kSidebarWidth)));
  Ignore(column.SetFill("sidebar.fill"));
  Ignore(column.SetPadding(Units(kSidebarPadding)));
  Ignore(column.SetShrink(0));
  Ignore(column.SetAlign(Align::kStretch));
  for (std::size_t place = 0; place < kPlaces; ++place) {
    auto button = MakeLine(kPlaceFill, kPlaceRadius, kSidebarPadding);
    auto content = MakeContent();
    Ignore(content->Add(MakeIcon(*application_, icons_, "folder")));
    Ignore(content->Add(MakeText(PlaceName(place), kBody)));
    Ignore(button->SetContent(std::move(content)));
    button->OnClicked([this, place] {
      browser_->ShowPlace(place);
      RefreshAfter();
    });
    if (const auto added = column.Add(std::move(button))) {
      places_.at(place) = &added->get();
    }
  }
}

// Shows the browser as it is: the sidebar's shown place, and a new content
// column in the place of the old (R54 to R56).
void FolderView::Refresh() {
  if (!open_ || main_ == nullptr) {
    return;
  }
  if (shown_) {
    shown_();
  }
  for (std::size_t place = 0; place < kPlaces; ++place) {
    if (toolkit::Button *button = places_.at(place)) {
      Ignore(button->SetFill(browser_->Place() == place ? kPlaceFillShown
                                                        : kPlaceFill));
    }
  }
  ShowContent();
  SelectionChanged();
}

// The header row, then the list or the message, in a column of their own that
// takes the old one's place. The old column is taken out and destroyed here,
// never from a handler of its own.
void FolderView::ShowContent() {
  if (content_ != nullptr) {
    const auto taken = main_->Remove(*content_);
    content_ = nullptr;
    record_.reset();
    if (!taken) {
      // A column that is not a child is a bug: add no other, so none stacks.
      return;
    }
  }
  auto column = main_->Add(std::make_unique<toolkit::Column>());
  if (!column) {
    return;
  }
  content_ = &column->get();
  Ignore(content_->SetGrow(1));
  Ignore(content_->SetAlign(Align::kStretch));
  auto header = std::make_unique<toolkit::Row>();
  Ignore(header->SetHeight(Length::Units(kRowHeight)));
  Ignore(header->SetPadding(
      Units(0), Units(kRowBoxPadding + kRowButtonPadding), Units(0),
      Units(kRowBoxPadding + kRowButtonPadding + kIconSide + kGap)));
  Ignore(header->SetGap(Units(kGap)));
  Ignore(header->SetAlign(Align::kCentre));
  Ignore(header->Add(MakeNameText("Name", kSecondary)));
  Ignore(header->Add(MakeColumnText("Kind", kSecondary, kKindWidth)));
  Ignore(header->Add(MakeColumnText("Size", kSecondary, kSizeWidth)));
  Ignore(content_->Add(std::move(header)));
  if (browser_->Message().empty()) {
    ShowList();
    return;
  }
  auto message = std::make_unique<toolkit::Column>();
  Ignore(message->SetPadding(Units(kMessagePadding)));
  Ignore(message->Add(MakeText(browser_->Message(), kSecondary)));
  Ignore(content_->Add(std::move(message)));
}

// The list of the shown folder's rows, which builds only those the worker
// wants, each from the listing the list was made for.
void FolderView::ShowList() {
  auto record = std::make_shared<ListRecord>();
  record->listing = browser_->Shown();
  record->styled = browser_->Selected();
  auto list = std::make_unique<toolkit::List>();
  Ignore(list->SetRowHeight(kRowHeight));
  Ignore(list->SetRowCount(static_cast<int>(record->listing->Rows().size())));
  Ignore(list->SetGrow(1));
  list->SetRowBuilder(
      [this, record](std::uint32_t at) { return BuildRow(record, at); });
  list->OnRowDropped([record](std::uint32_t row) { record->built.erase(row); });
  if (content_->Add(std::move(list))) {
    record_ = std::move(record);
  }
}

// Restyles a built row, in place, as selected or not.
void FolderView::StyleRow(const RowWidgets &widgets, bool selected) {
  Ignore(widgets.line->SetFill(selected ? kRowFillSelected : kRowFill));
  for (toolkit::Label *text : widgets.texts) {
    if (text != nullptr) {
      Ignore(text->SetColour(selected ? kRowTextSelected : kBody));
    }
  }
}

// A row of `record`'s listing: the icon, the name as it is shown, the kind and
// the size. The widgets are kept in the record until the list drops the row.
std::unique_ptr<toolkit::Widget> FolderView::BuildRow(
    const std::shared_ptr<ListRecord> &record, std::uint32_t at) {
  const std::vector<Row> &rows = record->listing->Rows();
  if (at >= rows.size()) {
    return nullptr;
  }
  const Row &row = rows.at(at);
  auto line = MakeLine(kRowFill, 0, kRowButtonPadding);
  Ignore(line->SetGrow(1));
  auto content = MakeContent();
  if (!row.more) {
    Ignore(content->Add(
        MakeIcon(*application_, icons_,
                 row.kind == Kind::kFolder ? "folder" : "document")));
  }
  RowWidgets widgets;
  widgets.line = line.get();
  if (const auto name = content->Add(MakeNameText(row.shown, kBody))) {
    widgets.texts.at(0) = &name->get();
  }
  if (const auto kind =
          content->Add(MakeColumnText(row.kind_text, kBody, kKindWidth))) {
    widgets.texts.at(1) = &kind->get();
  }
  if (const auto size =
          content->Add(MakeColumnText(row.size_text, kBody, kSizeWidth))) {
    widgets.texts.at(2) = &size->get();
  }
  // The content is destroyed when it is refused, and its labels with it.
  if (!line->SetContent(std::move(content))) {
    return line;
  }
  if (record->styled == std::optional<std::size_t>(at)) {
    StyleRow(widgets, true);
  }
  record->built[at] = widgets;
  line->OnClicked([this, record, at](std::uint32_t count) {
    RowClicked(record, at, count);
  });
  return line;
}

// A click on a row of the list: the second of a double click, a count of 2,
// opens a folder, which replaces the list after this handler, or tells the
// owner of a document; the first only moves the selection, in place.
void FolderView::RowClicked(const std::shared_ptr<ListRecord> &record,
                            std::uint32_t at, std::uint32_t count) {
  // Nothing after the close, and nothing for a list the folder has left.
  if (!open_ || record != record_ || record->listing != browser_->Shown()) {
    return;
  }
  Follow(browser_->Click(at, count));
}

// What an activation asks for: a new folder is shown after the handler that
// asked has returned; the selection is styled, and a document told.
void FolderView::Follow(const Activation &activation) {
  if (activation.Shown()) {
    RefreshAfter();
    return;
  }
  Restyle();
  SelectionChanged();
  if (activation.kind == Activation::Kind::kDocument && activated_) {
    activated_(activation.path);
  }
}

void FolderView::SelectionChanged() const {
  if (selected_) {
    selected_();
  }
}

// Styles the two rows the selection moved between, if they are built.
void FolderView::Restyle() {
  if (!record_) {
    return;
  }
  const std::optional<std::size_t> selected = browser_->Selected();
  if (record_->styled == selected) {
    return;
  }
  const auto apply = [this](std::optional<std::size_t> row, bool on) {
    if (!row) {
      return;
    }
    const auto found = record_->built.find(static_cast<std::uint32_t>(*row));
    if (found != record_->built.end()) {
      StyleRow(found->second, on);
    }
  };
  apply(record_->styled, false);
  apply(selected, true);
  record_->styled = selected;
}

void FolderView::OnKey(const toolkit::Key &key) {
  if (!key.pressed || !open_) {
    return;
  }
  if (key.keysym == kUp) {
    static_cast<void>(browser_->Up());
  } else if (key.keysym == kDown) {
    static_cast<void>(browser_->Down());
  } else if (key.keysym == kReturn) {
    Follow(browser_->Enter());
    return;
  } else {
    return;
  }
  Restyle();
  SelectionChanged();
}

void FolderView::RefreshAfter() {
  // After the close the owner destroys the window, which a refresh would meet.
  if (refreshing_ || !open_) {
    return;
  }
  refreshing_ = true;
  application_->Post([this] {
    refreshing_ = false;
    Refresh();
  });
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
