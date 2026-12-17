#include "files_window.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "browse/folder_view.h"
#include "command.h"
#include "core/files_app.h"
#include "core/go_to.h"
#include "core/keys.h"
#include "core/menu_state.h"
#include "core/path_text.h"
#include "core/system_ports.h"
#include "core/texts.h"

// The sizes and names are the spec's Files window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

using toolkit::Align;
using toolkit::Length;

constexpr toolkit::Size kWindowSize{800, 480};
constexpr toolkit::Size kWindowMinimum{600, 320};
constexpr int kToolbarHeight = 40;
constexpr int kToolbarPadding = 8;
constexpr int kStatusHeight = 24;
constexpr int kFilterWidth = 160;
constexpr int kGap = 8;

// The slow click's wait (R4), and how often, and how soon again, a rename
// that finds its row not yet built tries (R37's row is built after the turn).
constexpr int kSlowClickMs = 500;
constexpr int kRenameRetryMs = 20;
constexpr int kRenameTries = 25;

// The command of the owner that a key is, if it is one.
std::optional<Command> OwnedCommand(KeyCommand command) {
  switch (command) {
    case KeyCommand::kRename:
      return Command::kRename;
    case KeyCommand::kMoveToTrash:
      return Command::kMoveToTrash;
    case KeyCommand::kToggleHidden:
      return Command::kToggleHidden;
    case KeyCommand::kBack:
      return Command::kBack;
    case KeyCommand::kForward:
      return Command::kForward;
    default:
      return std::nullopt;
  }
}

// A row of `height` units, centered, with the toolbar's padding, added to
// `column`, or null when the toolkit refuses it.
toolkit::Row *AddBar(toolkit::Container &column, int height) {
  auto added = column.Add(std::make_unique<toolkit::Row>());
  if (!added) {
    return nullptr;
  }
  toolkit::Row &bar = added->get();
  Ignore(bar.SetHeight(Length::Units(height)));
  Ignore(bar.SetPadding(Units(0), Units(kToolbarPadding), Units(0),
                        Units(kToolbarPadding)));
  Ignore(bar.SetAlign(Align::kCentre));
  return &bar;
}

constexpr const char *kBackText = "\xE2\x80\xB9";
constexpr const char *kForwardText = "\xE2\x80\xBA";

}  // namespace

FilesWindow::FilesWindow(toolkit::Application &application,
                         const Services &services, Owner &owner, WindowId id,
                         const WindowRecord &start)
    : application_(&application),
      services_(services),
      owner_(&owner),
      id_(id),
      browser_(services.places, services.folders, services.clock),
      view_(application, browser_, application.BundleFolder().value_or(""),
            {.modified_column = true, .trash_place = true},
            [this] { ViewMark(); }),
      path_bar_(application, browser_, [this] {
        ViewMark();
        view_.Refresh();
      }) {
  ApplyRecord(start);
  WireView();
}

FilesWindow::~FilesWindow() { *alive_ = false; }

// The window's folder, sort and hidden setting as the record has them: a sort
// is a click on its header, a second click reversing it.
void FilesWindow::ApplyRecord(const WindowRecord &record) {
  if (record.folder != services_.places.home) {
    static_cast<void>(browser_.ShowFolder(record.folder));
  }
  if (record.column != Column::kName) {
    browser_.SortBy(record.column);
  }
  if (record.descending) {
    browser_.SortBy(record.column);
  }
  browser_.SetHidden(record.hidden);
}

void FilesWindow::WireView() {
  // A document is sent to the core, which finds the app that opens it.
  view_.OnActivated([this](const std::string &path) {
    Ignore(application_->OpenDocument(path));
  });
  view_.OnShown([this] { ShowBrowser(); });
  view_.OnSelected([this] { Selected(); });
  view_.OnRowClicked(
      [this](std::size_t /*row*/, std::uint32_t count, bool was_selected) {
        if (FilterFocused() && window_ != nullptr) {
          window_->ClearFocus();
        }
        if (count == 1 && was_selected) {
          Slow(activity_);
        }
      });
  view_.OnFieldDropped([this] {
    ++field_serial_;
    renaming_.reset();
    ClearMessage();
  });
}

void FilesWindow::Mark() const {
  if (services_.mark) {
    services_.mark();
  }
}

void FilesWindow::ViewMark() {
  Mark();
  ++activity_;
  CloseFields();
  ClearMessage();
}

bool FilesWindow::Open() {
  auto made = application_->CreateWindow(browser_.Title(), kWindowSize,
                                         {.minimum = kWindowMinimum});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  // The handlers outlive this window only when it fails to open, and then
  // they do nothing.
  window_->OnClose([this, alive = alive_] {
    // The window goes at the end of this turn; its owner is told after it,
    // once, however the close came.
    if (*alive && window_ != nullptr) {
      Ended();
    }
    return true;
  });
  window_->OnKey([this, alive = alive_](const toolkit::Key &key) {
    if (*alive) {
      HandleKey(key);
    }
  });
  window_->OnFocused([this, alive = alive_](bool focused) {
    if (!*alive) {
      return;
    }
    Mark();
    if (focused) {
      owner_->WindowFocused(*this);
    } else {
      modifiers_.Forget();
    }
  });
  window_->OnResized([this, alive = alive_](toolkit::Size size) {
    if (!*alive) {
      return;
    }
    Mark();
    view_.Resized(size.height - kToolbarHeight - kStatusHeight);
  });
  if (!BuildContent()) {
    // The window that was made must not stay on screen without its owner.
    toolkit::Window *const failed = window_;
    window_ = nullptr;
    view_.Close();
    failed->Close();
    return false;
  }
  return true;
}

// The window's rows: the view, the toolbar and the status bar.
bool FilesWindow::BuildContent() {
  const auto root = window_->SetContent(std::make_unique<toolkit::Row>());
  if (!root) {
    return false;
  }
  Ignore(root->get().SetAlign(Align::kStretch));
  if (!view_.Build(root->get())) {
    return false;
  }
  BuildToolbar();
  view_.Resized(kWindowSize.height - kToolbarHeight - kStatusHeight);
  view_.Refresh();
  BuildStatusBar();
  ShowStatus();
  return true;
}

void FilesWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  toolkit::Window *const closing = window_;
  Ended();
  closing->Close();
}

// The window is closing: its owner is told in the turn after, once.
void FilesWindow::Ended() {
  window_ = nullptr;
  view_.Close();
  application_->Post([this, alive = alive_] {
    if (*alive) {
      owner_->WindowClosed(*this);
    }
  });
}

void FilesWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

// Back, Forward, the path bar's place and the filter field, 40 high, above the
// content.
void FilesWindow::BuildToolbar() {
  toolkit::Row *const added = AddBar(view_.Main(), kToolbarHeight);
  if (added == nullptr) {
    return;
  }
  toolkit::Row &bar = *added;
  Ignore(bar.SetGap(Units(kGap)));
  auto back = std::make_unique<toolkit::Button>(kBackText);
  back->OnClicked([this] {
    ViewMark();
    GoBack();
  });
  auto forward = std::make_unique<toolkit::Button>(kForwardText);
  forward->OnClicked([this] {
    ViewMark();
    GoForward();
  });
  if (const auto button = bar.Add(std::move(back))) {
    back_ = &button->get();
  }
  if (const auto button = bar.Add(std::move(forward))) {
    forward_ = &button->get();
  }
  if (const auto slot = bar.Add(std::make_unique<toolkit::Row>())) {
    slot_ = &slot->get();
    Ignore(slot_->SetGrow(1));
    Ignore(slot_->SetAlign(Align::kCentre));
    Ignore(slot_->SetMinSize({0, 0}));
    static_cast<void>(path_bar_.Build(*slot_));
  }
  BuildFilter(bar);
}

// The filter field: always shown, out of the window's first focus (R30, R42).
void FilesWindow::BuildFilter(toolkit::Row &bar) {
  auto field = std::make_unique<toolkit::TextField>();
  Ignore(field->SetPlaceholder("Filter"));
  Ignore(field->SetWidth(Length::Units(kFilterWidth)));
  Ignore(field->SetShrink(0));
  field->SetFirstFocus(false);
  field->OnEdited([this](const std::string &text) {
    Mark();
    browser_.SetFilter(text);
    view_.RefreshAfter();
    return std::optional<std::string>();
  });
  field->OnFocusChanged([this](bool /*focused*/) { Mark(); });
  if (const auto added = bar.Add(std::move(field))) {
    filter_ = &added->get();
  }
}

// The status bar, 24 high, after the content (R26).
void FilesWindow::BuildStatusBar() {
  toolkit::Row *const added = AddBar(view_.Main(), kStatusHeight);
  if (added == nullptr) {
    return;
  }
  toolkit::Row &bar = *added;
  Ignore(bar.SetShrink(0));
  auto text = BodyLabel("", "text.secondary");
  Ignore(text->SetOverflow(toolkit::Overflow::kEllipsis));
  Ignore(text->SetGrow(1));
  Ignore(text->SetMinSize({0, 0}));
  if (const auto label = bar.Add(std::move(text))) {
    status_ = &label->get();
  }
}

bool FilesWindow::FieldOpen() const {
  return renaming_.has_value() || go_to_ != nullptr;
}

bool FilesWindow::FilterFocused() const {
  return filter_ != nullptr && filter_->HasFocus();
}

void FilesWindow::HandleKey(const toolkit::Key &key) {
  Mark();
  if (window_ == nullptr) {
    return;
  }
  if (!key.pressed) {
    modifiers_.Release(key.keysym);
    return;
  }
  if (!key.repeat) {
    modifiers_.Press(key.keysym);
  }
  ++activity_;
  ClearMessage();
  Act(KeyCommandOf(key.keysym, key.text, modifiers_, FieldOpen(),
                   FilterFocused()),
      key);
}

// What a key does once `KeyCommandOf` has said which it is (R4, R16, R17,
// R41): the operations are the owner's.
void FilesWindow::Act(KeyCommand command, const toolkit::Key &key) {
  if (const std::optional<Command> owned = OwnedCommand(command)) {
    owner_->WindowCommand(*this, *owned);
    return;
  }
  switch (command) {
    case KeyCommand::kNone:
      if (!FieldOpen() && !FilterFocused()) {
        view_.OnKey(key, false);
      }
      return;
    case KeyCommand::kCloseField:
      CloseFields();
      return;
    case KeyCommand::kClearFilter:
      ClearFilter();
      return;
    default:
      Move(command, key);
      return;
  }
}

// The selection's moves of the keys of R16 and R17.
void FilesWindow::Move(KeyCommand command, const toolkit::Key &key) {
  switch (command) {
    case KeyCommand::kFirst:
      Moved(browser_.First());
      return;
    case KeyCommand::kLast:
      Moved(browser_.Last());
      return;
    case KeyCommand::kPageUp:
      Moved(browser_.PageUp(view_.RowsPerPage()));
      return;
    case KeyCommand::kPageDown:
      Moved(browser_.PageDown(view_.RowsPerPage()));
      return;
    case KeyCommand::kTypeAhead:
      Moved(browser_.TypeAhead(key.text));
      return;
    default:
      return;
  }
}

void FilesWindow::Moved(bool changed) {
  if (changed) {
    view_.ShowSelection();
  }
}

// A slow click (R4): the click was on the row selected before it, and rename
// starts when 500 ms pass with no other click or key in this window.
void FilesWindow::Slow(std::uint64_t activity) {
  RunAfter(kSlowClickMs, [this, activity] {
    if (activity == activity_) {
      owner_->WindowCommand(*this, Command::kRename);
    }
  });
}

void FilesWindow::RunAfter(int delay_ms, std::function<void()> function) {
  application_->After(std::chrono::milliseconds(delay_ms),
                      [this, alive = alive_, function = std::move(function)] {
                        if (*alive && window_ != nullptr) {
                          function();
                        }
                      });
}

void FilesWindow::LaterIf(std::uint64_t serial,
                          std::function<void()> function) {
  application_->Post(
      [this, alive = alive_, serial, function = std::move(function)] {
        if (*alive && window_ != nullptr && serial == field_serial_) {
          function();
        }
      });
}

// Follows the browser in the window's title, the buttons, the path bar, the
// filter field and the status bar (R14, R26, R30). A new content ends the
// fields (R6, R15).
void FilesWindow::ShowBrowser() {
  if (window_ == nullptr || back_ == nullptr || forward_ == nullptr) {
    return;
  }
  ForgetFields();
  Ignore(window_->SetTitle(browser_.Title()));
  Ignore(back_->SetEnabled(browser_.CanGoBack()));
  Ignore(forward_->SetEnabled(browser_.CanGoForward()));
  path_bar_.Refresh();
  SyncFilter();
  ShowStatus();
}

// A change of folder empties the filter field and takes the focus off it, so
// the new folder's keys act at once (R30).
void FilesWindow::SyncFilter() {
  if (filter_ == nullptr) {
    return;
  }
  const bool moved = browser_.Path() != shown_folder_;
  shown_folder_ = browser_.Path();
  const std::string &filter = browser_.Options().filter;
  if (filter_->Text() != filter) {
    Ignore(filter_->SetText(filter));
  }
  if (moved && FilterFocused()) {
    window_->ClearFocus();
  }
}

void FilesWindow::Selected() {
  ShowStatus();
  owner_->WindowChanged(*this);
}

// The status bar's line (R26): the count and size of the shown rows, then the
// selected entry's name and size.
std::string FilesWindow::StatusText() {
  const auto shown = browser_.Shown();
  std::uint64_t bytes = 0;
  for (std::size_t each = 0; each < shown->Count(); ++each) {
    const Row &row = shown->RowAt(each);
    bytes += row.kind == Kind::kDocument ? row.size : 0;
  }
  std::optional<StatusSelection> selected;
  if (const auto row = browser_.SelectedRow()) {
    const Row &entry = shown->RowAt(*row);
    selected =
        StatusSelection{.name = entry.shown, .size_text = entry.size_text};
  }
  return files::StatusText(shown->Count(), bytes, selected);
}

void FilesWindow::ShowStatus() {
  if (status_ == nullptr) {
    return;
  }
  Ignore(status_->SetText(message_.empty() ? StatusText() : message_));
}

void FilesWindow::SetMessage(const std::string &message) {
  message_ = message;
  ShowStatus();
}

void FilesWindow::ClearMessage() {
  if (!message_.empty()) {
    message_.clear();
    ShowStatus();
  }
}

WindowRecord FilesWindow::Record() const {
  const ViewOptions &options = browser_.Options();
  return {.folder = browser_.Path(),
          .column = options.column,
          .descending = options.descending,
          .hidden = options.hidden};
}

std::optional<std::string> FilesWindow::SelectedName() const {
  const auto row = browser_.SelectedRow();
  if (!row) {
    return std::nullopt;
  }
  return browser_.Shown()->RowAt(*row).name;
}

std::optional<std::string> FilesWindow::SelectedPath() const {
  const auto name = SelectedName();
  if (!name) {
    return std::nullopt;
  }
  return Join(browser_.Path(), *name);
}

Selection FilesWindow::SelectionKind() const {
  const auto row = browser_.SelectedRow();
  if (!row) {
    return Selection::kNone;
  }
  const Row &entry = browser_.Shown()->RowAt(*row);
  if (entry.kind == Kind::kFolder) {
    return Selection::kFolder;
  }
  return entry.kind == Kind::kDocument ? Selection::kDocument
                                       : Selection::kOther;
}

void FilesWindow::SetPins(std::vector<std::string> pins) {
  browser_.SetPins(std::move(pins));
  view_.RebuildSidebar();
}

void FilesWindow::Reload(const std::optional<std::string> &select) {
  browser_.Reload(select);
  view_.Refresh();
  view_.ShowSelection();
}

void FilesWindow::Refresh() { view_.Refresh(); }

void FilesWindow::GoBack() {
  browser_.Back();
  view_.RefreshAfter();
}

void FilesWindow::GoForward() {
  browser_.Forward();
  view_.RefreshAfter();
}

void FilesWindow::ToggleHidden() {
  browser_.SetHidden(!browser_.Options().hidden);
  view_.RefreshAfter();
}

void FilesWindow::OpenSelected() { view_.OpenSelected(); }

void FilesWindow::FocusFilter() {
  CloseFields();
  if (filter_ != nullptr) {
    filter_->Focus();
  }
}

void FilesWindow::ClearFilter() {
  if (filter_ == nullptr) {
    return;
  }
  Ignore(filter_->SetText(""));
  browser_.SetFilter("");
  if (FilterFocused() && window_ != nullptr) {
    window_->ClearFocus();
  }
  view_.Refresh();
}

// The rename and Go to Folder fields end, renaming and going nowhere.
void FilesWindow::CloseFields() {
  ++field_serial_;
  if (renaming_) {
    renaming_.reset();
    view_.CloseField();
    ClearMessage();
  }
  CloseGoTo();
}

// A refresh has destroyed the content, and with it the rename field.
void FilesWindow::ForgetFields() {
  ++field_serial_;
  if (renaming_) {
    renaming_.reset();
    ClearMessage();
  }
  CloseGoTo();
}

void FilesWindow::CloseGoTo() {
  if (go_to_ == nullptr || slot_ == nullptr) {
    return;
  }
  go_to_ = nullptr;
  slot_->Clear();
  static_cast<void>(path_bar_.Build(*slot_));
}

void FilesWindow::StartRename() {
  CloseFields();
  if (!browser_.SelectedRow()) {
    return;
  }
  view_.ShowSelection();
  TryRename(field_serial_, 0);
}

// Opens the field when the selected row is built, which it isn't until the
// worker has scrolled to it and asked: tries again a little later.
void FilesWindow::TryRename(std::uint64_t serial, int attempt) {
  if (serial != field_serial_ || window_ == nullptr) {
    return;
  }
  const auto row = browser_.SelectedRow();
  if (!row) {
    return;
  }
  const Row &entry = browser_.Shown()->RowAt(*row);
  toolkit::TextField *const field = view_.OpenField(entry.shown);
  if (field == nullptr) {
    if (attempt < kRenameTries) {
      RunAfter(kRenameRetryMs,
               [this, serial, attempt] { TryRename(serial, attempt + 1); });
    }
    return;
  }
  renaming_ = Renaming{.folder = browser_.Path(),
                       .old_name = entry.name,
                       .shown = entry.shown,
                       .field = field};
  WireRename(*field, serial);
}

// The rename field's edits are checked (R5), Enter renames (R6), and losing
// the window's focused control closes it (R6, R44).
void FilesWindow::WireRename(toolkit::TextField &field, std::uint64_t serial) {
  field.OnEdited([this, serial](const std::string &text) {
    Mark();
    if (serial == field_serial_ && renaming_) {
      CheckRename(text);
    }
    return std::optional<std::string>();
  });
  field.OnSubmitted([this, serial] {
    Mark();
    LaterIf(serial, [this, serial] { CommitRename(serial); });
  });
  field.OnFocusChanged([this, serial](bool focused) {
    Mark();
    if (!focused) {
      LaterIf(serial, [this] { CloseFields(); });
    }
  });
}

void FilesWindow::CheckRename(const std::string &text) {
  if (!renaming_) {
    return;
  }
  const Renaming &renaming = *renaming_;
  const auto rule =
      services_.operations.CheckName(renaming.folder, renaming.old_name, text);
  if (rule) {
    SetMessage(RuleLine(*rule, DisplayName(text)));
  } else {
    ClearMessage();
  }
}

void FilesWindow::CommitRename(std::uint64_t serial) {
  if (!renaming_ || serial != field_serial_) {
    return;
  }
  const std::string text = renaming_->field->Text();
  if (services_.operations.CheckName(renaming_->folder, renaming_->old_name,
                                     text)) {
    return;
  }
  const Renaming done = *renaming_;
  CloseFields();
  if (text != done.old_name && text != done.shown) {
    owner_->WindowRenamed(*this, done.folder, done.old_name, text);
  }
}

// Go to Folder's field in the path bar's place, holding the shown folder
// (R15).
void FilesWindow::OpenGoTo() {
  CloseFields();
  if (slot_ == nullptr) {
    return;
  }
  slot_->Clear();
  auto field = std::make_unique<toolkit::TextField>();
  Ignore(field->SetText(ShownText(services_.places, browser_.Path())));
  Ignore(field->SetGrow(1));
  const std::uint64_t serial = field_serial_;
  field->OnSubmitted([this, serial] {
    Mark();
    LaterIf(serial, [this, serial] { SubmitGoTo(serial); });
  });
  field->OnFocusChanged([this, serial](bool focused) {
    Mark();
    if (!focused) {
      LaterIf(serial, [this] { CloseFields(); });
    }
  });
  toolkit::TextField *const entry = field.get();
  if (!slot_->Add(std::move(field))) {
    static_cast<void>(path_bar_.Build(*slot_));
    return;
  }
  go_to_ = entry;
  entry->Focus();
}

// Enter in the Go to Folder field: the folder it names is shown, or the
// refusal is the status message and the field stays.
void FilesWindow::SubmitGoTo(std::uint64_t serial) {
  if (go_to_ == nullptr || serial != field_serial_) {
    return;
  }
  const auto folder = GoTo(go_to_->Text(), services_.files, services_.places);
  if (!folder) {
    SetMessage(FailureLine(folder.error()));
    return;
  }
  CloseFields();
  static_cast<void>(browser_.ShowFolder(*folder));
  view_.Refresh();
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
