#include "file_dialog.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/core/list_keys.h"
#include "browse/core/places.h"
#include "browse/folder_view.h"
#include "core/save_name.h"
#include "ignore.h"
#include "window_parts.h"

// The sizes and names are the spec's Save and Open windows, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::texteditor {

namespace {

constexpr toolkit::Size kWindowSize{600, 440};
constexpr std::uint32_t kEscape = 0xff1b;
// About the height the window leaves the list, in logical units, which sets
// how far a page moves the selection.
constexpr int kContentHeight = 300;
// The place `documents` is the third of the sidebar (desktop R54).
constexpr std::size_t kDocumentsPlace = 2;

toolkit::Metric Role(const char *role) { return toolkit::Metric::Role(role); }

// The folder of `path`, which is empty when it has no folder.
std::string FolderOf(const std::string &path) {
  const std::size_t slash = path.rfind('/');
  return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

}  // namespace

FileDialog::FileDialog(toolkit::Application &application,
                       files::FolderSource &source, files::Clock &clock,
                       std::string home, std::string icons, Handlers handlers)
    : application_(&application),
      home_(std::move(home)),
      handlers_(std::move(handlers)),
      browser_(files::PlacesOf(home_), source, clock),
      view_(application, browser_, std::move(icons), {}, nullptr),
      bar_(application, browser_, [this] { view_.Refresh(); }) {}

bool FileDialog::OpenSave(const std::string &name, const std::string &folder,
                          const std::string &path,
                          std::vector<std::string> pins) {
  return Open(true, name, folder, path, std::move(pins));
}

bool FileDialog::OpenOpen(const std::string &folder, const std::string &path,
                          std::vector<std::string> pins) {
  return Open(false, {}, folder, path, std::move(pins));
}

bool FileDialog::Open(bool save, const std::string &name,
                      const std::string &folder, const std::string &path,
                      std::vector<std::string> pins) {
  save_ = save;
  browser_.SetPins(std::move(pins));
  auto made =
      application_->CreateWindow(save ? "Save" : "Open", kWindowSize,
                                 {.resizable = false, .minimum = kWindowSize});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  WatchWindow();
  toolkit::Column *column = SetCardContent(*window_);
  if (column == nullptr) {
    Close();
    return false;
  }
  if (save) {
    BuildNameRow(*column, name);
  }
  if (!BuildList(*column)) {
    Close();
    return false;
  }
  BuildButtons(*column, save);
  view_.OnActivated([this](const std::string &opened) {
    if (!save_ && handlers_.on_open) {
      handlers_.on_open(opened);
    }
  });
  view_.OnSelected([this] { UpdateAction(); });
  view_.OnShown([this] { bar_.Refresh(); });
  ShowStart(folder, path);
  view_.Refresh();
  UpdateAction();
  return true;
}

// Has the window tell the owner when it is closed or Escape is pressed, and
// pass every other key to the list.
void FileDialog::WatchWindow() {
  window_->OnClose([this] {
    if (handlers_.on_escaped) {
      handlers_.on_escaped();
    }
    // The owner closes the dialog, if it is to close.
    return false;
  });
  window_->OnFocused([this](bool focused) {
    if (!focused) {
      modifiers_.Forget();
    }
  });
  window_->OnKey([this](const toolkit::Key &key) {
    if (!key.pressed) {
      modifiers_.Release(key.keysym);
      return;
    }
    modifiers_.Press(key.keysym);
    if (key.keysym == kEscape) {
      if (handlers_.on_escaped) {
        handlers_.on_escaped();
      }
      return;
    }
    view_.OnKey(key, true);
    ListKey(key);
  });
}

// In the Open window, a press of text searches the list, and Home, End, Page
// Up and Page Down move the selection, each scrolled to (R16, R17). The Save
// window's name field takes the text.
void FileDialog::ListKey(const toolkit::Key &key) {
  if (save_) {
    return;
  }
  bool moved = false;
  switch (files::ListKeyOf(key.keysym, key.text, modifiers_)) {
    case files::ListKey::kFirst:
      moved = browser_.First();
      break;
    case files::ListKey::kLast:
      moved = browser_.Last();
      break;
    case files::ListKey::kPageUp:
      moved = browser_.PageUp(view_.RowsPerPage());
      break;
    case files::ListKey::kPageDown:
      moved = browser_.PageDown(view_.RowsPerPage());
      break;
    case files::ListKey::kTypeAhead:
      moved = browser_.TypeAhead(key.text);
      break;
    case files::ListKey::kNone:
      break;
  }
  if (moved) {
    view_.ShowSelection();
  }
}

// The list of the folder's files, which grows to fill what the buttons leave.
bool FileDialog::BuildList(toolkit::Container &column) {
  auto list = column.Add(std::make_unique<toolkit::Row>());
  if (!list || !view_.Build(list->get())) {
    return false;
  }
  Ignore(list->get().SetAlign(toolkit::Align::kStretch));
  Ignore(list->get().SetGrow(1));
  // The path bar is the content's first child, above the list.
  if (!bar_.Build(view_.Main())) {
    return false;
  }
  view_.Resized(kContentHeight);
  return true;
}

// `Save as:` and the field holding the name, which is Save's to press.
void FileDialog::BuildNameRow(toolkit::Container &column,
                              const std::string &name) {
  auto added = column.Add(std::make_unique<toolkit::Row>());
  if (!added) {
    return;
  }
  toolkit::Row &row = added->get();
  Ignore(row.SetGap(Role("card.gap")));
  Ignore(row.SetAlign(toolkit::Align::kCentre));
  Ignore(row.Add(std::make_unique<toolkit::Label>("Save as:")));
  auto field = std::make_unique<toolkit::TextField>();
  Ignore(field->SetText(name));
  Ignore(field->SetGrow(1));
  field->OnEdited([this](const std::string & /*text*/) {
    UpdateAction();
    return std::optional<std::string>();
  });
  field->OnSubmitted([this] { Press(); });
  if (const auto placed = row.Add(std::move(field))) {
    field_ = &placed->get();
  }
}

// Cancel, then Save or Open, aligned to the end.
void FileDialog::BuildButtons(toolkit::Container &column, bool save) {
  toolkit::Row *buttons = AddButtonRow(column);
  if (buttons == nullptr) {
    return;
  }
  toolkit::Row &row = *buttons;
  auto cancel = std::make_unique<toolkit::Button>("Cancel");
  cancel->OnClicked([this] {
    if (handlers_.on_escaped) {
      handlers_.on_escaped();
    }
  });
  Ignore(row.Add(std::move(cancel)));
  auto action = std::make_unique<toolkit::Button>(save ? "Save" : "Open");
  action->OnClicked([this] { Press(); });
  if (const auto placed = row.Add(std::move(action))) {
    action_ = &placed->get();
  }
}

// The list begins in `folder`, else in the folder of `path` below home, else in
// `documents`.
void FileDialog::ShowStart(const std::string &folder, const std::string &path) {
  if (!folder.empty() && browser_.ShowFolder(folder)) {
    return;
  }
  const std::string folder_of = FolderOf(path);
  if (folder_of.starts_with(home_ + '/') && browser_.ShowFolder(folder_of)) {
    return;
  }
  static_cast<void>(browser_.ShowFolder(
      files::PlacePath(files::PlacesOf(home_), kDocumentsPlace)));
}

void FileDialog::UpdateAction() {
  if (action_ == nullptr) {
    return;
  }
  const bool enabled = save_ ? field_ != nullptr && SaveEnabled(field_->Text())
                             : browser_.SelectedDocument().has_value();
  Ignore(action_->SetEnabled(enabled));
}

// The answering button: Save gives the folder and the name, Open the selected
// document.
void FileDialog::Press() {
  if (save_) {
    if (field_ != nullptr && SaveEnabled(field_->Text()) && handlers_.on_save) {
      handlers_.on_save(browser_.Path(), field_->Text());
    }
    return;
  }
  const std::optional<std::string> document = browser_.SelectedDocument();
  if (document && handlers_.on_open) {
    handlers_.on_open(*document);
  }
}

void FileDialog::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

void FileDialog::Close() {
  if (window_ == nullptr) {
    return;
  }
  window_->Close();
  window_ = nullptr;
  view_.Close();
  // The handler is copied: it may destroy the dialog that held it.
  application_->Post([closed = handlers_.on_closed] {
    if (closed) {
      closed();
    }
  });
}

}  // namespace solibre::texteditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
