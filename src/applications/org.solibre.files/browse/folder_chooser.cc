#include "folder_chooser.h"
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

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
#include <solibre/toolkit/file_chooser.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include <solibre/toolkit/error.h>

#include <solibre/file-chooser/browser.h>
#include "folder_view.h"
#include "list_selection.h"
#include "path_bar.h"

// The sizes and names are the spec's Save and Open windows, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

using toolkit::Ignore;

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

}  // namespace

// The windows open now, each of which asks to be told of a change in the
// pinned folders while it is.
class FolderChooser::OpenWindows {
 public:
  /// A window that is told of a change.
  class Window {
   public:
    Window() = default;
    Window(const Window &) = delete;
    Window &operator=(const Window &) = delete;
    Window(Window &&) = delete;
    Window &operator=(Window &&) = delete;
    virtual ~Window() = default;
    virtual void PinsChanged() = 0;
  };

  void Add(Window &window) { windows_.push_back(&window); }
  void Remove(const Window &window) { std::erase(windows_, &window); }
  void PinsChanged() {
    for (Window *window : windows_) {
      window->PinsChanged();
    }
  }

 private:
  std::vector<Window *> windows_;
};

namespace {

// One Save or Open window: Files' list of the shown folder, with the name
// field of a Save and the button that answers it.
class ChooserWindow final : public toolkit::FileChooser,
                            public FolderChooser::OpenWindows::Window {
 public:
  ChooserWindow(toolkit::Application &application,
                fileoperations::FolderSource &source, std::string home,
                std::string icons, toolkit::ChooserAnswers &answers,
                FolderChooser::PinsNow pins,
                std::shared_ptr<FolderChooser::OpenWindows> open)
      : application_(&application),
        answers_(&answers),
        pins_(std::move(pins)),
        open_(std::move(open)),
        home_(std::move(home)),
        browser_(fileoperations::PlacesOf(home_), source, selection_,
                 filechooser::Reach::kWithoutTrash),
        view_(application, browser_, selection_, std::move(icons), {}, nullptr),
        bar_(application, browser_, [this] { view_.Refresh(); }) {}

  ~ChooserWindow() override { open_->Remove(*this); }
  ChooserWindow(const ChooserWindow &) = delete;
  ChooserWindow &operator=(const ChooserWindow &) = delete;
  ChooserWindow(ChooserWindow &&) = delete;
  ChooserWindow &operator=(ChooserWindow &&) = delete;

  // Shows the pinned folders as they are now.
  void PinsChanged() override {
    browser_.SetPins(pins_());
    view_.RebuildSidebar();
  }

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

  void Close() override { Finish(std::nullopt, std::nullopt); }

 private:
  bool Open(bool save, const std::string &name, const std::string &folder,
            const std::string &path) {
    save_ = save;
    // The Open window's list searches and pages (R9); the Save window's name
    // field takes the text.
    view_.SetListKeys(!save);
    browser_.SetPins(pins_());
    auto made = application_->CreateWindow(
        save ? "Save" : "Open", kWindowSize,
        {.resizable = false, .minimum = kWindowSize});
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
        Finish(opened, std::nullopt);
      }
    });
    view_.OnSelected([this] { UpdateAction(); });
    view_.OnShown([this] { bar_.Refresh(); });
    ShowStart(folder, path);
    view_.Refresh();
    UpdateAction();
    open_->Add(*this);
    return true;
  }

  // A window that couldn't be built is closed with nothing answered: the
  // layer takes the false from `ShowSave` or `ShowOpen` as the window's escape.
  void Discard() {
    open_->Remove(*this);
    window_->Close();
    window_ = nullptr;
    view_.Close();
  }

  // Has the window tell the layer when it is closed or Escape is pressed, and
  // pass every other key to the list.
  void WatchWindow() {
    window_->OnClose([this] {
      Finish(std::nullopt, std::nullopt);
      // The layer closes the chooser, if it is to close.
      return false;
    });
    window_->OnKey([this](const toolkit::Key &key) {
      if (!key.pressed) {
        return;
      }
      if (key.keysym == kEscape) {
        Finish(std::nullopt, std::nullopt);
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
    // The path bar is the content's first child, above the list.
    return bar_.Build(view_.Main());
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
    cancel->OnClicked([this] { Finish(std::nullopt, std::nullopt); });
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
    static_cast<void>(browser_.ShowFolder(fileoperations::PlacePath(
        fileoperations::PlacesOf(home_), kDocumentsPlace)));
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
        Finish(std::nullopt,
               toolkit::SaveTarget{browser_.Path(), field_->Text()});
      }
      return;
    }
    if (std::optional<std::string> document = browser_.SelectedDocument()) {
      Finish(std::move(document), std::nullopt);
    }
  }

  // Closes the window, then, in the next turn, answers once (toolkit-parts
  // R41): the path or the target chosen, or none. A second call, and a call
  // with no window, answer nothing more.
  void Finish(std::optional<std::string> opened,
              std::optional<toolkit::SaveTarget> saved) {
    if (window_ == nullptr) {
      return;
    }
    open_->Remove(*this);
    window_->Close();
    window_ = nullptr;
    view_.Close();
    // The answers outlive the chooser, which the layer destroys in the answer.
    application_->Post([answers = answers_, save = save_,
                        opened = std::move(opened), saved = std::move(saved)] {
      if (save) {
        answers->SaveAnswered(saved);
      } else {
        answers->OpenAnswered(opened);
      }
    });
  }

  toolkit::Application *application_;
  toolkit::ChooserAnswers *answers_;
  FolderChooser::PinsNow pins_;
  std::shared_ptr<FolderChooser::OpenWindows> open_;
  std::string home_;
  ListSelection selection_;
  filechooser::Browser browser_;
  FolderView view_;
  PathBar bar_;
  toolkit::Window *window_ = nullptr;
  toolkit::TextField *field_ = nullptr;
  toolkit::Button *action_ = nullptr;
  bool save_ = false;
};

}  // namespace

FolderChooser::FolderChooser(toolkit::Application &application,
                             fileoperations::FolderSource &source,
                             std::string home, std::string icons, PinsNow pins)
    : application_(&application),
      source_(&source),
      home_(std::move(home)),
      icons_(std::move(icons)),
      pins_(std::move(pins)),
      open_(std::make_shared<OpenWindows>()) {}

FolderChooser::FolderChooser(toolkit::Application &application,
                             fileoperations::FolderSource &source,
                             std::string home, std::string icons)
    : FolderChooser(application, source, std::move(home), std::move(icons),
                    [] { return std::vector<std::string>(); }) {}

std::unique_ptr<toolkit::FileChooser> FolderChooser::Make(
    toolkit::ChooserAnswers &answers) {
  return std::make_unique<ChooserWindow>(*application_, *source_, home_, icons_,
                                         answers, pins_, open_);
}

void FolderChooser::PinsChanged() { open_->PinsChanged(); }

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-end
