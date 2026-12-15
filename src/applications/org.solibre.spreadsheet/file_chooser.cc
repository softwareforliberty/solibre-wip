#include "file_chooser.h"

// jscpd:ignore-start (a copy of Text Editor's file_dialog, until the
// shared-file-parts adoption run makes both use `org.solibre.file-chooser`)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/file_chooser.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/core/places.h"
#include "browse/folder_view.h"
#include "ignore.h"

// The sizes and names are the spec's Save and Open windows, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::spreadsheet {

namespace {

constexpr toolkit::Size kWindowSize{600, 440};
constexpr std::uint32_t kEscape = 0xff1b;
// The place `documents` is the third of the sidebar (desktop R54).
constexpr std::size_t kDocumentsPlace = 2;
constexpr std::size_t kLongestName = 255;

toolkit::Metric Role(const char *role) { return toolkit::Metric::Role(role); }

// The folder of `path`, which is empty when it has no folder.
std::string FolderOf(const std::string &path) {
  const std::size_t slash = path.rfind('/');
  return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// Whether Save is enabled for `name`: 1 to 255 bytes, not `.` or `..`, with no
// `/`, and not starting with `.`.
bool SaveEnabled(const std::string &name) {
  return !name.empty() && name.size() <= kLongestName && name != "." &&
         name != ".." && !name.starts_with('.') &&
         name.find('/') == std::string::npos;
}

// Makes `window`'s content a column with a card's padding and gap, its
// children stretched, and gives the column, or null when the window refuses.
toolkit::Column *SetCardContent(toolkit::Window &window) {
  const auto content = window.SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    return nullptr;
  }
  toolkit::Column &column = content->get();
  Ignore(column.SetPadding(Role("card.padding")));
  Ignore(column.SetGap(Role("card.gap")));
  Ignore(column.SetAlign(toolkit::Align::kStretch));
  return &column;
}

// Adds a row to `column` for buttons, aligned to the end, and gives it, or null
// when the column refuses.
toolkit::Row *AddButtonRow(toolkit::Container &column) {
  auto added = column.Add(std::make_unique<toolkit::Row>());
  if (!added) {
    return nullptr;
  }
  toolkit::Row &row = added->get();
  Ignore(row.SetJustify(toolkit::Justify::kEnd));
  Ignore(row.SetGap(Role("card.gap")));
  return &row;
}

// One Save or Open window: Files' list of the shown folder, with the name
// field of a Save and the button that answers it.
class ChooserWindow final : public toolkit::FileChooser {
 public:
  ChooserWindow(toolkit::Application &application, files::FolderSource &source,
                files::Clock &clock, std::string home, std::string icons,
                toolkit::ChooserAnswers &answers)
      : application_(&application),
        answers_(&answers),
        home_(std::move(home)),
        browser_(files::PlacesOf(home_), source, clock),
        view_(application, browser_, std::move(icons), {}, nullptr) {}

  bool ShowSave(const std::string &name, const std::string &folder,
                const std::string &path) override {
    return Open(true, name, folder, path);
  }

  bool ShowOpen(const std::string &folder, const std::string &path) override {
    return Open(false, {}, folder, path);
  }

  void Raise() override {
    if (window_ != nullptr) {
      Ignore(window_->Raise());
    }
  }

  void Close() override {
    if (window_ == nullptr) {
      return;
    }
    window_->Close();
    window_ = nullptr;
    view_.Close();
    // The answers outlive the chooser, which the layer destroys after this.
    toolkit::ChooserAnswers *const answers = answers_;
    application_->Post([answers] { answers->Closed(); });
  }

 private:
  bool Open(bool save, const std::string &name, const std::string &folder,
            const std::string &path) {
    save_ = save;
    auto made = application_->CreateWindow(save ? "Save" : "Open", kWindowSize,
                                           kWindowSize, false);
    if (!made) {
      return false;
    }
    window_ = &made->get();
    WatchWindow();
    toolkit::Column *column = SetCardContent(*window_);
    if (column == nullptr) {
      Discard();
      return false;
    }
    if (save) {
      BuildNameRow(*column, name);
    }
    if (!BuildList(*column)) {
      Discard();
      return false;
    }
    BuildButtons(*column, save);
    view_.OnActivated([this](const std::string &opened) {
      if (!save_) {
        answers_->Opened(opened);
      }
    });
    view_.OnSelected([this] { UpdateAction(); });
    ShowStart(folder, path);
    view_.Refresh();
    UpdateAction();
    return true;
  }

  // A window that couldn't be built is closed with nothing answered: the
  // layer takes the false from `ShowSave` or `ShowOpen` as the window's escape.
  void Discard() {
    window_->Close();
    window_ = nullptr;
    view_.Close();
  }

  // Has the window tell the layer when it is closed or Escape is pressed, and
  // pass every other key to the list.
  void WatchWindow() {
    window_->OnClose([this] {
      answers_->Escaped();
      // The layer closes the chooser, if it is to close.
      return false;
    });
    window_->OnKey([this](const toolkit::Key &key) {
      if (!key.pressed) {
        return;
      }
      if (key.keysym == kEscape) {
        answers_->Escaped();
        return;
      }
      view_.OnKey(key, true);
    });
  }

  // The list of the folder's files, which grows to fill what the buttons leave.
  bool BuildList(toolkit::Container &column) {
    auto list = column.Add(std::make_unique<toolkit::Row>());
    if (!list || !view_.Build(list->get())) {
      return false;
    }
    Ignore(list->get().SetAlign(toolkit::Align::kStretch));
    Ignore(list->get().SetGrow(1));
    return true;
  }

  // `Save as:` and the field holding the name, which is Save's to press.
  void BuildNameRow(toolkit::Container &column, const std::string &name) {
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
  void BuildButtons(toolkit::Container &column, bool save) {
    toolkit::Row *buttons = AddButtonRow(column);
    if (buttons == nullptr) {
      return;
    }
    auto cancel = std::make_unique<toolkit::Button>("Cancel");
    cancel->OnClicked([this] { answers_->Escaped(); });
    Ignore(buttons->Add(std::move(cancel)));
    auto action = std::make_unique<toolkit::Button>(save ? "Save" : "Open");
    action->OnClicked([this] { Press(); });
    if (const auto placed = buttons->Add(std::move(action))) {
      action_ = &placed->get();
    }
  }

  // The list begins in `folder`, else in the folder of `path` below home, else
  // in `documents`.
  void ShowStart(const std::string &folder, const std::string &path) {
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

  void UpdateAction() {
    if (action_ == nullptr) {
      return;
    }
    const bool enabled = save_
                             ? field_ != nullptr && SaveEnabled(field_->Text())
                             : browser_.SelectedDocument().has_value();
    Ignore(action_->SetEnabled(enabled));
  }

  // The answering button: Save gives the folder and the name, Open the
  // selected document.
  void Press() {
    if (save_) {
      if (field_ != nullptr && SaveEnabled(field_->Text())) {
        answers_->Saved(browser_.Path(), field_->Text());
      }
      return;
    }
    if (const std::optional<std::string> document =
            browser_.SelectedDocument()) {
      answers_->Opened(*document);
    }
  }

  toolkit::Application *application_;
  toolkit::ChooserAnswers *answers_;
  std::string home_;
  files::Browser browser_;
  files::FolderView view_;
  toolkit::Window *window_ = nullptr;
  toolkit::TextField *field_ = nullptr;
  toolkit::Button *action_ = nullptr;
  bool save_ = false;
};

}  // namespace

SheetFileChooser::SheetFileChooser(toolkit::Application &application,
                                   files::FolderSource &source,
                                   files::Clock &clock, std::string home,
                                   std::string icons)
    : application_(&application),
      source_(&source),
      clock_(&clock),
      home_(std::move(home)),
      icons_(std::move(icons)) {}

std::unique_ptr<toolkit::FileChooser> SheetFileChooser::Make(
    toolkit::ChooserAnswers &answers) {
  return std::make_unique<ChooserWindow>(*application_, *source_, *clock_,
                                         home_, icons_, answers);
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-end
