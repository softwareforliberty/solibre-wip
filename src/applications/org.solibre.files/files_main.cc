#include "files_main.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>

#include "app_undo.h"
#include "browse/core/places.h"
#include "command.h"
#include "core/files_app.h"
#include "core/menu_state.h"
#include "core/operations.h"
#include "core/path_text.h"
#include "core/properties.h"
#include "core/system_ports.h"
#include "core/texts.h"
#include "core/trash.h"
#include "files_menus.h"
#include "files_window.h"
#include "properties_window.h"

namespace solibre::files {

namespace {

// The config is dispatched this soon after an edit, then each time twice as
// late while it isn't synced, to at most 5 seconds (design: The config).
constexpr int kFirstDispatchMs = 100;
constexpr int kMostDispatchMs = 5000;

}  // namespace

FilesMain::FilesMain(toolkit::Application &application, const Ports &ports,
                     Pump pump, Mark mark)
    : application_(&application),
      ports_(ports),
      places_(ports.places),
      pump_(std::move(pump)),
      mark_(std::move(mark)),
      undo_(application),
      operations_(ports.files, ports.records, ports.clock, places_, undo_),
      pins_(ports.pins, places_),
      records_(ports.windows, places_),
      menus_(application, [this](Command command) {
        Marked();
        Execute(command, Target());
      }) {}

void FilesMain::Marked() const {
  if (mark_) {
    mark_();
  }
}

bool FilesMain::Start() {
  if (!menus_.Build()) {
    return false;
  }
  // The Undo item follows the step, which the stack settles after the turn.
  undo_.OnChanged([this] { UpdateMenus(); });
  // On `reopen` Files opens a window, whether it has some or none.
  application_->OnReopen([this] {
    Marked();
    static_cast<void>(OpenWindow({.folder = places_.home}));
  });
  application_->OnQuit([this] {
    Marked();
    // The windows' closes of a quit leave the records as they are (R29).
    records_.Stop();
    return true;
  });
  bool opened = false;
  for (const WindowRecord &record : records_.Start(ports_.files)) {
    opened = OpenWindow(record) || opened;
  }
  UpdateMenus();
  return opened;
}

bool FilesMain::OpenWindow(const WindowRecord &record) {
  const WindowId id = app_.Open();
  FilesWindow::Owner &owner = *this;
  auto made = std::make_unique<FilesWindow>(
      *application_,
      FilesWindow::Services{.folders = ports_.folders,
                            .clock = ports_.clock,
                            .files = ports_.files,
                            .operations = operations_,
                            .places = places_,
                            .mark = mark_},
      owner, id, record);
  made->GetBrowser().SetPins(pins_.List());
  FilesWindow &window = *made;
  windows_[id] = std::move(made);
  static_cast<void>(records_.Opened(id));
  if (!window.Open()) {
    // The display refused the window: nothing opens, and the rest carry on.
    records_.Closed(id);
    app_.Closed(id);
    windows_.erase(id);
    recorded_.erase(id);
    return false;
  }
  UpdateMenus();
  return true;
}

FilesWindow *FilesMain::Find(WindowId window) {
  const auto found = windows_.find(window);
  return found == windows_.end() ? nullptr : found->second.get();
}

FilesWindow *FilesMain::Target() {
  const std::optional<WindowId> target = app_.Target();
  return target ? Find(*target) : nullptr;
}

void FilesMain::WindowClosed(FilesWindow &window) {
  const WindowId id = window.Id();
  records_.Closed(id);
  app_.Closed(id);
  recorded_.erase(id);
  windows_.erase(id);
  Edited();
  UpdateMenus();
}

void FilesMain::WindowFocused(FilesWindow &window) {
  app_.Focused(window.Id());
  UpdateMenus();
}

// The window's folder, selection, sort or hidden setting may have changed: the
// record follows it and the menus follow the selection.
void FilesMain::WindowChanged(FilesWindow &window) {
  const WindowRecord record = window.Record();
  const auto known = recorded_.find(window.Id());
  if (known == recorded_.end() || !(known->second == record)) {
    recorded_[window.Id()] = record;
    records_.Changed(window.Id(), record);
    Edited();
  }
  if (&window == Target()) {
    UpdateMenus();
  }
}

void FilesMain::WindowCommand(FilesWindow &window, Command command) {
  Marked();
  // A key or click of a window acts on that window, which has the focus.
  app_.Focused(window.Id());
  UpdateMenus();
  Execute(command, &window);
}

// Enter in the rename field (R6): the entry is renamed, then an own refresh
// selects it.
void FilesMain::WindowRenamed(FilesWindow &window, const std::string &folder,
                              const std::string &old_name,
                              const std::string &new_name) {
  Apply(operations_.Rename(folder, old_name, new_name), &window);
}

// Carries out a command of a menu or a key on `target`, closing its fields
// first (R6, R15), when the command's item is enabled.
void FilesMain::Execute(Command command, FilesWindow *target) {
  if (target != nullptr) {
    target->CloseFields();
    // The status message stays until the next key, click or menu pick (R26).
    target->ClearMessage();
  }
  UpdateMenus();
  if (!Enabled(state_, command)) {
    return;
  }
  if (command == Command::kNewWindow) {
    static_cast<void>(OpenWindow({.folder = places_.home}));
  } else if (command == Command::kCloseWindow) {
    CloseTarget();
  } else if (target != nullptr) {
    Operate(command, *target);
  }
  UpdateMenus();
}

// The commands that act on a target window.
void FilesMain::Operate(Command command, FilesWindow &target) {
  if (Modify(command, target)) {
    return;
  }
  switch (command) {
    case Command::kOpen:
      target.OpenSelected();
      return;
    case Command::kRename:
      target.StartRename();
      return;
    case Command::kProperties:
      ShowProperties(target);
      return;
    case Command::kEmptyTrash:
      ShowEmptyTrash(target);
      return;
    case Command::kAddToSidebar:
    case Command::kRemoveFromSidebar:
      ChangePin(command, target);
      return;
    default:
      Navigate(command, target);
      return;
  }
}

// The commands of the window's own view: the filter, the hidden entries, the
// history and Go to Folder.
void FilesMain::Navigate(Command command, FilesWindow &target) {
  switch (command) {
    case Command::kToggleHidden:
      target.ToggleHidden();
      return;
    case Command::kFilter:
      target.FocusFilter();
      return;
    case Command::kBack:
      target.GoBack();
      return;
    case Command::kForward:
      target.GoForward();
      return;
    case Command::kGoTo:
      target.OpenGoTo();
      return;
    default:
      return;
  }
}

// The commands that change the file system, which `Operations` runs; whether
// `command` is one.
bool FilesMain::Modify(Command command, FilesWindow &target) {
  const std::string selected = target.SelectedPath().value_or("");
  switch (command) {
    case Command::kNewFolder:
      target.ClearFilter();
      NewFolder(target);
      return true;
    case Command::kDuplicate:
      target.ClearFilter();
      Apply(operations_.Duplicate(selected), &target);
      return true;
    case Command::kMoveToTrash:
      Apply(operations_.MoveToTrash(selected), &target);
      return true;
    case Command::kPutBack:
      // The menu state allows it only on a Trash entry (R9).
      Apply(operations_.PutBack(BaseName(selected)), &target);
      return true;
    case Command::kUndo:
      if (const std::optional<Outcome> undone = undo_.Undo()) {
        Apply(*undone, &target);
      }
      return true;
    default:
      return false;
  }
}

// New Folder (R3): the folder is made and selected, and its name is put in a
// field to rename (R4); a folder that couldn't be made starts no rename.
void FilesMain::NewFolder(FilesWindow &target) {
  const Outcome outcome = operations_.NewFolder(target.GetBrowser().Path());
  Apply(outcome, &target);
  if (!outcome.failure) {
    target.StartRename();
  }
}

// Add to Sidebar and Remove from Sidebar (R19): the selected folder, else the
// shown one.
void FilesMain::ChangePin(Command command, FilesWindow &target) {
  const std::optional<std::string> path = PinCandidate(target);
  if (!path) {
    return;
  }
  if (command == Command::kAddToSidebar) {
    if (const auto failure = pins_.Add(*path)) {
      target.SetMessage(FailureLine(*failure));
      return;
    }
  } else if (!pins_.Remove(*path)) {
    return;
  }
  PinsChanged();
}

// Every window's sidebar follows the pins at once (R19).
void FilesMain::PinsChanged() {
  for (const auto &[id, window] : windows_) {
    window->SetPins(pins_.List());
  }
  Edited();
}

// What Add to Sidebar would pin and Remove from Sidebar unpin.
std::optional<std::string> FilesMain::PinCandidate(const FilesWindow &window) {
  if (window.SelectionKind() == Selection::kFolder) {
    return window.SelectedPath();
  }
  return window.GetBrowser().Path();
}

// Shows the outcome of an operation the same way whatever made it (design:
// One operation, one outcome): pins and windows follow a folder that was
// renamed or moved to the Trash (R20), each window showing a folder it
// changed reads it again, and the failure is the target's status message.
void FilesMain::Apply(const Outcome &outcome, FilesWindow *target) {
  ApplyMoves(outcome);
  for (const auto &[id, window] : windows_) {
    const auto &changed = outcome.changed;
    if (std::ranges::find(changed, window->GetBrowser().Path()) !=
        changed.end()) {
      window->Reload(outcome.select);
    } else if (outcome.renamed || outcome.trashed_folder) {
      window->Refresh();
    }
  }
  if (outcome.failure && target != nullptr) {
    target->SetMessage(FailureLine(*outcome.failure));
  }
  UpdateMenus();
}

// The pins and the windows' histories follow a folder that moved (R20).
void FilesMain::ApplyMoves(const Outcome &outcome) {
  bool pins_moved = false;
  if (outcome.renamed) {
    pins_moved = pins_.Follow(outcome.renamed->from, outcome.renamed->to);
    for (const auto &[id, window] : windows_) {
      window->GetBrowser().Follow(outcome.renamed->from, outcome.renamed->to);
    }
  }
  if (outcome.trashed_folder) {
    const std::string &path = *outcome.trashed_folder;
    pins_moved = pins_.RemoveBelow(path) || pins_moved;
    for (const auto &[id, window] : windows_) {
      window->GetBrowser().Leave(path, Parent(path));
    }
  }
  if (pins_moved) {
    PinsChanged();
  }
}

// Close Window: the window that last had the focus, of any kind (desktop R53).
void FilesMain::CloseTarget() {
  const std::optional<WindowId> id = app_.CloseTarget();
  if (!id) {
    return;
  }
  if (FilesWindow *const window = Find(*id)) {
    window->Close();
  } else if (const auto found = properties_.find(*id);
             found != properties_.end()) {
    found->second->Close();
  }
}

// Properties on the selected entry, else the shown folder (R28); asking again
// for an entry with a window open raises it.
void FilesMain::ShowProperties(FilesWindow &target) {
  const std::string path =
      target.SelectedPath().value_or(target.GetBrowser().Path());
  for (const auto &[id, window] : properties_) {
    if (window->Path() == path) {
      window->Raise();
      return;
    }
  }
  const auto selected = target.GetBrowser().SelectedRow();
  std::optional<std::string> row_kind;
  if (selected) {
    row_kind = target.GetBrowser().Shown()->RowAt(*selected).kind_text;
  }
  const auto view =
      PropertiesOf(places_, ports_.files, ports_.folders, path,
                   target.GetBrowser().Options().hidden, row_kind);
  if (!view) {
    return;
  }
  const WindowId id = app_.OpenProperties(target.Id());
  if (id == 0) {
    return;
  }
  auto made = std::make_unique<PropertiesWindow>(
      *application_, path, view->title, view->rows,
      [this, id] { ForgetProperties(id); },
      [this, id] { PropertiesFocused(id); });
  PropertiesWindow &window = *made;
  properties_[id] = std::move(made);
  if (!window.Open()) {
    ForgetProperties(id);
  }
}

// Empty Trash… (R10): a prompt dialog owned by the target window, raised when
// it is shown already; its `Empty Trash` empties the Trash as it is then.
void FilesMain::ShowEmptyTrash(FilesWindow &target) {
  if (empty_trash_ != nullptr) {
    empty_trash_->Raise();
    return;
  }
  const auto held = operations_.TrashCount();
  const auto owner = target.AsOwner();
  if (!held || !owner) {
    return;
  }
  auto shown = toolkit::PromptDialog<EmptyTrash>::Show(
      *application_, owner, "Files", EmptyTrashText(*held),
      {{.title = "Cancel",
        .role = toolkit::ButtonRole::kCancel,
        .value = std::nullopt},
       {.title = "Empty Trash",
        .role = toolkit::ButtonRole::kDestructive,
        .value = EmptyTrash::kEmpty}});
  if (!shown) {
    return;
  }
  empty_trash_ = &shown->get();
  empty_trash_->OnAnswer([this](const std::optional<EmptyTrash> &answer) {
    EmptyTrashAnswered(answer);
  });
}

// The question was answered, or its window closed: `Empty Trash` empties the
// Trash, anything else does nothing.
void FilesMain::EmptyTrashAnswered(const std::optional<EmptyTrash> &answer) {
  empty_trash_ = nullptr;
  if (answer) {
    Apply(operations_.EmptyTrash(), Target());
  }
}

// A Properties window has the focus.
void FilesMain::PropertiesFocused(WindowId window) {
  app_.Focused(window);
  UpdateMenus();
}

// A Properties window has closed.
void FilesMain::ForgetProperties(WindowId window) {
  app_.Closed(window);
  properties_.erase(window);
  UpdateMenus();
}

MenuFacts FilesMain::FactsOf(FilesWindow *target) {
  MenuFacts facts;
  facts.target = target != nullptr;
  facts.can_close = app_.CanClose();
  facts.trash_holds = operations_.TrashHolds();
  facts.can_undo = undo_.CanUndo();
  facts.undo_title = undo_.Title();
  if (target == nullptr) {
    return facts;
  }
  const Browser &browser = target->GetBrowser();
  const std::optional<std::string> path = target->SelectedPath();
  facts.selection = target->SelectionKind();
  facts.selection_protected = path && IsProtected(places_, *path);
  facts.in_trash = browser.ShowsTrash();
  facts.readable = browser.Readable();
  // Only a Trash entry (R9): not what a trashed folder holds.
  facts.can_put_back = facts.in_trash && path && IsTrashEntry(places_, *path) &&
                       operations_.CanPutBack(BaseName(*path));
  const std::optional<std::string> pin = PinCandidate(*target);
  facts.can_add_pin = pin && pins_.CanAdd(*pin);
  facts.can_remove_pin = pin && pins_.CanRemove(*pin);
  facts.hidden_shown = browser.Options().hidden;
  facts.can_back = browser.CanGoBack();
  facts.can_forward = browser.CanGoForward();
  return facts;
}

void FilesMain::UpdateMenus() {
  state_ = MenuStateOf(FactsOf(Target()));
  menus_.Apply(state_);
}

// A pin or a record changed: the config is dispatched soon (design: The
// config), and again later while the service doesn't hold it.
void FilesMain::Edited() {
  if (dispatch_due_ || !pump_) {
    return;
  }
  dispatch_due_ = true;
  dispatch_delay_ms_ = kFirstDispatchMs;
  application_->After(std::chrono::milliseconds(dispatch_delay_ms_),
                      [this] { Dispatch(); });
}

void FilesMain::Dispatch() {
  Marked();
  if (pump_()) {
    dispatch_due_ = false;
    return;
  }
  dispatch_delay_ms_ = std::min(dispatch_delay_ms_ * 2, kMostDispatchMs);
  application_->After(std::chrono::milliseconds(dispatch_delay_ms_),
                      [this] { Dispatch(); });
}

}  // namespace solibre::files
