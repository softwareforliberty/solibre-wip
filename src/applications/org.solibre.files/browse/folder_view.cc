#include "folder_view.h"
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/ports.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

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
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/listing.h>
#include <solibre/file-chooser/sidebar.h>
#include "list_selection.h"

// The sizes and names are the spec's Files window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

using toolkit::Ignore;

namespace {

using toolkit::Align;
using toolkit::Length;
using toolkit::TextAlign;

constexpr int kSidebarWidth = 168;
constexpr int kSidebarPadding = 8;
constexpr int kPlaceHeight = 28;
constexpr int kPlaceRadius = 6;
constexpr int kRowHeight = 28;
constexpr int kKindWidth = 96;
constexpr int kSizeWidth = 88;
constexpr int kModifiedWidth = 136;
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

constexpr const char *kUpArrow = " \xE2\x86\x91";
constexpr const char *kDownArrow = " \xE2\x86\x93";

constexpr const char *kBody = "text.body";
constexpr const char *kSecondary = "text.secondary";
constexpr const char *kPlaceFill = "sidebar.item";
constexpr const char *kPlaceFillShown = "sidebar.item.fill.selected";
constexpr const char *kRowFill = "list.row.fill";
constexpr const char *kRowFillSelected = "list.row.fill.selected";
constexpr const char *kRowTextSelected = "list.row.text.selected";

// A text of a fixed width, which ends at the right.
std::unique_ptr<toolkit::Label> MakeColumnText(const std::string &text,
                                               const char *colour, int width) {
  auto label = toolkit::Label::Body(text, colour)
                   .value_or(std::make_unique<toolkit::Label>(text));
  Ignore(label->SetWidth(Length::Units(width)));
  Ignore(label->SetShrink(0));
  Ignore(label->SetAlign(TextAlign::kEnd));
  return label;
}

// The name, which takes the rest of the row and ends in an ellipsis.
std::unique_ptr<toolkit::Label> MakeNameText(const std::string &text,
                                             const char *colour) {
  auto label = toolkit::Label::Body(text, colour)
                   .value_or(std::make_unique<toolkit::Label>(text));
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

// The name of the icon of an entry's kind: `folder`, or one of the kinds', or
// `document` for the rest. Until the toolkit's stock icons draw them (R12).
const char *IconOf(fileoperations::EntryKind kind) {
  // In the order of `EntryKind`.
  static constexpr std::array<const char *, 10> kIcons{
      "folder", "document", "document", "document", "text",
      "image",  "pdf",      "audio",    "video",    "archive"};
  return kIcons.at(static_cast<std::size_t>(kind));
}

// The name of the icon of a sidebar button: `trash` for the Trash, else
// `folder`.
const char *IconOf(const filechooser::SidebarButton &button) {
  return button.role == filechooser::SidebarButton::Role::kTrash ? "trash"
                                                                 : "folder";
}

// The row that is a button's content: its parts side by side, centred.
std::unique_ptr<toolkit::Row> MakeContent() {
  auto content = std::make_unique<toolkit::Row>();
  Ignore(content->SetGrow(1));
  Ignore(content->SetGap(toolkit::Metric::Units(kGap)));
  Ignore(content->SetAlign(Align::kCentre));
  return content;
}

// A button that is a row of the list or an item of the sidebar.
std::unique_ptr<toolkit::Button> MakeLine(const char *fill, int radius,
                                          int padding) {
  auto button = std::make_unique<toolkit::Button>("");
  Ignore(button->SetFill(fill));
  Ignore(button->SetRadius(toolkit::Metric::Units(radius)));
  Ignore(button->SetHeight(Length::Units(kPlaceHeight)));
  Ignore(button->SetPadding(
      toolkit::Metric::Units(0), toolkit::Metric::Units(padding),
      toolkit::Metric::Units(0), toolkit::Metric::Units(padding)));
  return button;
}

// The header's text of a column: its name, and the arrow of the sort when it is
// the sorted one (R21).
std::string HeaderText(const char *name, filechooser::Column column,
                       const filechooser::ViewOptions &options) {
  if (options.column != column) {
    return name;
  }
  return std::string(name) + (options.descending ? kDownArrow : kUpArrow);
}

}  // namespace

FolderView::FolderView(toolkit::Application &application,
                       filechooser::Browser &browser, ListSelection &selection,
                       std::string icons, Features features, TurnMark mark)
    : application_(&application),
      browser_(&browser),
      selection_(&selection),
      icons_(std::move(icons)),
      features_(features),
      mark_(std::move(mark)) {}

void FolderView::Close() {
  open_ = false;
  selection_->Detach();
}

void FolderView::Mark() const {
  if (mark_) {
    mark_();
  }
}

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

// The sidebar: a column of the places' buttons in a scroll view, which scrolls
// when they don't fit (R19).
void FolderView::BuildSidebar(toolkit::Container &root) {
  auto sidebar = root.Add(std::make_unique<toolkit::Column>());
  if (!sidebar) {
    return;
  }
  toolkit::Column &column = sidebar->get();
  Ignore(column.SetWidth(Length::Units(kSidebarWidth)));
  Ignore(column.SetFill("sidebar.fill"));
  Ignore(column.SetShrink(0));
  Ignore(column.SetAlign(Align::kStretch));
  const auto scroll = column.Add(std::make_unique<toolkit::ScrollView>());
  if (!scroll) {
    return;
  }
  Ignore(scroll->get().SetGrow(1));
  const auto inner =
      scroll->get().SetContent(std::make_unique<toolkit::Column>());
  if (!inner) {
    return;
  }
  places_column_ = &inner->get();
  Ignore(places_column_->SetPadding(toolkit::Metric::Units(kSidebarPadding)));
  Ignore(places_column_->SetAlign(Align::kStretch));
  BuildPlaces();
}

// A button for each of the browser's places, pinned folders and Trash, each of
// the `folder` icon, or the button's own, and its name.
void FolderView::BuildPlaces() {
  places_ = browser_->Sidebar();
  place_buttons_.clear();
  for (const filechooser::SidebarButton &place : places_) {
    auto button = MakeLine(kPlaceFill, kPlaceRadius, kSidebarPadding);
    auto content = MakeContent();
    Ignore(content->Add(MakeIcon(*application_, icons_, IconOf(place))));
    Ignore(content->Add(
        toolkit::Label::Body(place.label, kBody)
            .value_or(std::make_unique<toolkit::Label>(place.label))));
    Ignore(button->SetContent(std::move(content)));
    button->OnClicked([this, folder = place.folder] {
      Mark();
      static_cast<void>(browser_->ShowFolder(folder));
      RefreshAfter();
    });
    const auto added = places_column_->Add(std::move(button));
    place_buttons_.push_back(added ? &added->get() : nullptr);
  }
}

void FolderView::RebuildSidebar() {
  if (places_column_ == nullptr) {
    return;
  }
  places_column_->Clear();
  BuildPlaces();
  StyleSidebar();
}

// Fills the button of the shown folder: the Trash's when the Trash is shown,
// else the first whose folder it is.
void FolderView::StyleSidebar() {
  bool found = false;
  for (std::size_t each = 0; each < places_.size(); ++each) {
    const filechooser::SidebarButton &place = places_.at(each);
    const bool shown =
        !found && (place.role == filechooser::SidebarButton::Role::kTrash
                       ? browser_->ShowsTrash()
                       : place.folder == browser_->Path());
    found = found || shown;
    if (toolkit::Button *button = place_buttons_.at(each)) {
      Ignore(button->SetFill(shown ? kPlaceFillShown : kPlaceFill));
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
  StyleSidebar();
  ShowContent();
  SelectionChanged();
}

// The header row, then the list or the message, in a column of their own put
// in the old one's place, so what the owner added after it stays after it. The
// old column is taken out and destroyed here, never from a handler of its own.
void FolderView::ShowContent() {
  toolkit::Column *old = content_;
  auto column = old != nullptr
                    ? main_->Insert(*old, std::make_unique<toolkit::Column>())
                    : main_->Add(std::make_unique<toolkit::Column>());
  if (!column) {
    return;
  }
  if (old != nullptr) {
    // The list goes with the column: the selection is held until the next.
    selection_->Detach();
    content_ = nullptr;
    record_.reset();
    field_row_.reset();
    if (!main_->Remove(*old)) {
      // A column that is not a child is a bug: keep no other, so none stacks.
      [[maybe_unused]] const auto dropped = main_->Remove(column->get());
      return;
    }
  }
  content_ = &column->get();
  Ignore(content_->SetGrow(1));
  Ignore(content_->SetAlign(Align::kStretch));
  BuildHeader();
  if (browser_->Message().empty()) {
    ShowList();
    return;
  }
  auto message = std::make_unique<toolkit::Column>();
  Ignore(message->SetPadding(toolkit::Metric::Units(kMessagePadding)));
  Ignore(message->Add(
      toolkit::Label::Body(browser_->Message(), kSecondary)
          .value_or(std::make_unique<toolkit::Label>(browser_->Message()))));
  Ignore(content_->Add(std::move(message)));
}

// The header: a button for each column, which sorts by it and ends in an arrow
// when it is the sorted one (R21), lined up with the rows' columns.
void FolderView::BuildHeader() {
  auto header = std::make_unique<toolkit::Row>();
  Ignore(header->SetHeight(Length::Units(kRowHeight)));
  Ignore(header->SetPadding(
      toolkit::Metric::Units(0),
      toolkit::Metric::Units(kRowBoxPadding + kRowButtonPadding),
      toolkit::Metric::Units(0),
      toolkit::Metric::Units(kRowBoxPadding + kRowButtonPadding + kIconSide +
                             kGap)));
  Ignore(header->SetGap(toolkit::Metric::Units(kGap)));
  Ignore(header->SetAlign(Align::kCentre));
  struct Part {
    const char *name;
    filechooser::Column column;
    int width;  // 0 for the name, which takes the rest.
  };
  const filechooser::ViewOptions &options = browser_->Options();
  const std::array<Part, 4> parts{
      {{"Name", filechooser::Column::kName, 0},
       {"Kind", filechooser::Column::kKind, kKindWidth},
       {"Size", filechooser::Column::kSize, kSizeWidth},
       {"Modified", filechooser::Column::kModified, kModifiedWidth}}};
  for (const Part &part : parts) {
    if (part.column == filechooser::Column::kModified &&
        !features_.modified_column) {
      continue;
    }
    auto button = std::make_unique<toolkit::Button>("");
    Ignore(button->SetFill(kRowFill));
    Ignore(button->SetPadding(
        toolkit::Metric::Units(0), toolkit::Metric::Units(0),
        toolkit::Metric::Units(0), toolkit::Metric::Units(0)));
    auto text =
        part.width == 0
            ? MakeNameText(HeaderText(part.name, part.column, options),
                           kSecondary)
            : MakeColumnText(HeaderText(part.name, part.column, options),
                             kSecondary, part.width);
    Ignore(button->SetContent(std::move(text)));
    if (part.width == 0) {
      Ignore(button->SetGrow(1));
      Ignore(button->SetMinSize({0, 0}));
    } else {
      Ignore(button->SetWidth(Length::Units(part.width)));
      Ignore(button->SetShrink(0));
    }
    button->OnClicked([this, column = part.column] {
      Mark();
      browser_->SortBy(column);
      RefreshAfter();
    });
    Ignore(header->Add(std::move(button)));
  }
  Ignore(content_->Add(std::move(header)));
}

// The list of the shown folder's rows, which builds only those the worker
// wants, each from the listing the list was made for.
void FolderView::ShowList() {
  auto record = std::make_shared<ListRecord>();
  record->listing = browser_->Shown();
  record->styled = browser_->SelectedRow();
  auto list = std::make_unique<toolkit::List>();
  record->list = list.get();
  Ignore(list->SetRowHeight(kRowHeight));
  Ignore(list->SetRowCount(static_cast<int>(record->listing->Size())));
  Ignore(list->SetGrow(1));
  list->SetRowBuilder(
      [this, record](std::uint32_t at) { return BuildRow(record, at); });
  // A refusal leaves the list without its keys and type-ahead.
  if (list_keys_ && list->SetKeysEnabled(true)) {
    list->SetTypeAhead([record](std::uint32_t row) {
      return row < record->listing->Count() ? record->listing->RowAt(row).shown
                                            : std::string();
    });
  }
  list->OnSelected(
      [this, record](std::uint32_t row) { ListSelected(record, row); });
  list->OnRowDropped([this, record](std::uint32_t row) {
    record->built.erase(row);
    if (field_row_ && field_row_->row == row && record == record_) {
      field_row_.reset();
      if (field_dropped_) {
        field_dropped_();
      }
    }
  });
  if (content_->Add(std::move(list))) {
    record_ = std::move(record);
    field_row_.reset();
    selection_->Attach(*record_->list);
  }
}

// What the list's keys selected: the owner is marked as at a click, the row of
// more items, which the list holds as a row, gives way to the last entry, the
// rows are restyled, and the owner is told.
void FolderView::ListSelected(const std::shared_ptr<ListRecord> &record,
                              std::uint32_t row) {
  Mark();
  if (!open_ || record != record_) {
    return;
  }
  const std::size_t entries = record->listing->Count();
  if (row >= entries) {
    selection_->Select(entries == 0 ? std::nullopt
                                    : std::optional<std::size_t>(entries - 1));
  }
  Restyle();
  SelectionChanged();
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

// What a row of `record` shows as its size: a folder's count, read as the row
// is built (R27), unless the list is the one the folder has left.
std::string FolderView::SizeOf(const ListRecord &record,
                               std::uint32_t at) const {
  const filechooser::Row &row = record.listing->RowAt(at);
  if (row.kind == fileoperations::Kind::kFolder && !row.more &&
      record.listing == browser_->Shown()) {
    return browser_->CountText(at);
  }
  return row.size_text;
}

// The parts of a row, added to `parent`: the icon, the name, the kind, the
// size and, when asked, the modified time. The name is `field` when it is
// given, which then holds the shown name. The labels are in the order of the
// widgets' texts.
std::array<toolkit::Label *, 4> FolderView::AddParts(
    toolkit::Container &parent, const filechooser::Row &row,
    const std::string &size, const toolkit::TextField *field) {
  std::array<toolkit::Label *, 4> labels{};
  if (!row.more) {
    Ignore(parent.Add(MakeIcon(*application_, icons_, IconOf(row.icon))));
  }
  const std::array<std::pair<const std::string *, int>, 4> columns{
      {{&row.shown, 0},
       {&row.kind_text, kKindWidth},
       {&size, kSizeWidth},
       {&row.modified_text, kModifiedWidth}}};
  for (std::size_t column = 0; column < columns.size(); ++column) {
    if (column == 3 && (!features_.modified_column || row.more)) {
      break;
    }
    const auto &[text, width] = columns.at(column);
    if (column == 0 && field != nullptr) {
      continue;
    }
    auto label = width == 0 ? MakeNameText(*text, kBody)
                            : MakeColumnText(*text, kBody, width);
    if (const auto added = parent.Add(std::move(label))) {
      labels.at(column) = &added->get();
    }
  }
  return labels;
}

// The button of a row of `record`'s listing: the icon, the name as it is
// shown, the kind, the size and, when asked, the modified time. Its widgets
// are kept in the record until the list drops the row.
std::unique_ptr<toolkit::Button> FolderView::BuildLine(
    const std::shared_ptr<ListRecord> &record, std::uint32_t at) {
  const filechooser::Row &row = record->listing->RowAt(at);
  auto line = MakeLine(kRowFill, 0, kRowButtonPadding);
  Ignore(line->SetGrow(1));
  auto content = MakeContent();
  RowWidgets widgets;
  widgets.line = line.get();
  widgets.texts = AddParts(*content, row, SizeOf(*record, at), nullptr);
  // The content is destroyed when it is refused, and its labels with it.
  if (!line->SetContent(std::move(content))) {
    return nullptr;
  }
  if (record->styled == std::optional<std::size_t>(at)) {
    StyleRow(widgets, true);
  }
  record->built[at] = widgets;
  line->OnClicked([this, record, at](toolkit::Click click) {
    HandleRowClick(record, at, click.count);
  });
  return line;
}

// A row of `record`'s listing: a holder whose one child is the row's button.
std::unique_ptr<toolkit::Widget> FolderView::BuildRow(
    const std::shared_ptr<ListRecord> &record, std::uint32_t at) {
  if (at >= record->listing->Size()) {
    return nullptr;
  }
  auto holder = std::make_unique<toolkit::Row>();
  Ignore(holder->SetGrow(1));
  Ignore(holder->SetAlign(Align::kStretch));
  if (auto line = BuildLine(record, at)) {
    toolkit::Row *held = holder.get();
    if (holder->Add(std::move(line))) {
      record->built[at].holder = held;
    } else {
      record->built.erase(at);
    }
  }
  return holder;
}

// A click on a row of the list: the owner is told first, then the second of a
// double click, a count of 2, opens a folder, which replaces the list after
// this handler, or tells the owner of a document; the first only moves the
// selection, in place.
void FolderView::HandleRowClick(const std::shared_ptr<ListRecord> &record,
                                std::uint32_t at, std::uint32_t count) {
  Mark();
  // Nothing after the close, and nothing for a list the folder has left.
  if (!open_ || record != record_ || record->listing != browser_->Shown()) {
    return;
  }
  if (clicked_) {
    clicked_(at, count,
             browser_->SelectedRow() == std::optional<std::size_t>(at));
  }
  Follow(browser_->Click(at, count));
}

// What an activation asks for: a new folder is shown after the handler that
// asked has returned; the selection is styled, and a document told.
void FolderView::Follow(const filechooser::Activation &activation) {
  if (activation.Shown()) {
    RefreshAfter();
    return;
  }
  ShowSelection();
  if (activation.kind == filechooser::Activation::Kind::kDocument &&
      activated_) {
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
  const std::optional<std::size_t> selected = browser_->SelectedRow();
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

void FolderView::ShowSelection() {
  Restyle();
  const std::optional<std::size_t> selected = browser_->SelectedRow();
  if (record_ && record_->list != nullptr && selected) {
    Ignore(record_->list->ScrollTo(static_cast<std::uint32_t>(*selected)));
  }
  SelectionChanged();
}

void FolderView::OpenSelected() {
  Mark();
  if (open_) {
    Follow(browser_->Enter());
  }
}

void FolderView::OnKey(const toolkit::Key &key, bool with_return) {
  Mark();
  if (!key.pressed || !open_) {
    return;
  }
  if (key.keysym == kUp) {
    static_cast<void>(browser_->Up());
  } else if (key.keysym == kDown) {
    static_cast<void>(browser_->Down());
  } else if (key.keysym == kReturn && with_return) {
    Follow(browser_->Enter());
    return;
  } else {
    return;
  }
  ShowSelection();
}

// The row of the selection with a field in its name's place: a row that is
// the button's look, which a field can be in, in the button's place.
toolkit::TextField *FolderView::OpenField(const std::string &text) {
  CloseField();
  const std::optional<std::size_t> selected = browser_->SelectedRow();
  if (!record_ || !selected) {
    return nullptr;
  }
  const auto at = static_cast<std::uint32_t>(*selected);
  const auto found = record_->built.find(at);
  if (found == record_->built.end() || found->second.holder == nullptr) {
    return nullptr;
  }
  toolkit::Row *holder = found->second.holder;
  const filechooser::Row &row = record_->listing->RowAt(at);
  // The button, and the labels it holds, are destroyed here.
  const auto taken = holder->Remove(*found->second.line);
  record_->built.erase(found);
  auto frame = std::make_unique<toolkit::Row>();
  Ignore(frame->SetGrow(1));
  Ignore(frame->SetFill(kRowFillSelected));
  Ignore(frame->SetHeight(Length::Units(kRowHeight)));
  Ignore(frame->SetPadding(
      toolkit::Metric::Units(0), toolkit::Metric::Units(kRowButtonPadding),
      toolkit::Metric::Units(0), toolkit::Metric::Units(kRowButtonPadding)));
  Ignore(frame->SetGap(toolkit::Metric::Units(kGap)));
  Ignore(frame->SetAlign(Align::kCentre));
  auto field = std::make_unique<toolkit::TextField>();
  // Typing in it is the field's own, not a step of Files' undo (R12).
  field->SetJoinsUndo(false);
  Ignore(field->SetText(text));
  Ignore(field->SetGrow(1));
  toolkit::TextField *entry = field.get();
  Ignore(frame->Add(MakeIcon(*application_, icons_, IconOf(row.icon))));
  Ignore(frame->Add(std::move(field)));
  const auto labels = AddParts(*frame, row, SizeOf(*record_, at), entry);
  for (toolkit::Label *label : labels) {
    if (label != nullptr) {
      Ignore(label->SetColour(kRowTextSelected));
    }
  }
  toolkit::Row *shown = frame.get();
  if (!holder->Add(std::move(frame))) {
    return nullptr;
  }
  field_row_ = FieldRow{at, holder, shown, entry};
  entry->Focus();
  return entry;
}

void FolderView::CloseField() {
  if (!field_row_) {
    return;
  }
  const FieldRow closing = *field_row_;
  field_row_.reset();
  // The field's row, and the field, are destroyed here.
  const auto taken = closing.holder->Remove(*closing.shown);
  if (!record_) {
    return;
  }
  if (auto line = BuildLine(record_, closing.row)) {
    if (closing.holder->Add(std::move(line))) {
      record_->built[closing.row].holder = closing.holder;
    } else {
      record_->built.erase(closing.row);
    }
  }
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
