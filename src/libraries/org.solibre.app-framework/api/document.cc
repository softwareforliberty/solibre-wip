#include <solibre/app-framework/document.h>

// jscpd:ignore-start (each file names the headers it uses)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
// jscpd:ignore-end

#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/app-framework/recent_store.h>
#include <solibre/file-operations/watcher.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/undo_items.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/error.h>
#include <solibre/undo/undo_stack.h>

#include "core/document_state.h"
#include "document_impl.h"

namespace solibre::appframework {

using toolkit::Ignore;

namespace {

// R47: the steps a document keeps, and the bytes its steps hold, unless its
// own constructor says otherwise.
constexpr std::size_t kDefaultStepLimit = 100;
constexpr std::size_t kDefaultByteLimit = std::size_t{250} * 1024 * 1024;

}  // namespace

Document::Document(toolkit::Application &application,
                   memory::MemoryPort &memory)
    : stack_(std::make_unique<undo::UndoStack>(memory)) {
  static_cast<void>(application);
  // R47: the defaults, which the document's own constructor may change and
  // the controller leaves as they are.
  std::ignore = stack_->SetLimit(kDefaultStepLimit);
  stack_->SetByteLimit(kDefaultByteLimit);
  // The Edit menu's items ask the document, whose `Undo` and `Redo` an app may
  // override (a spreadsheet's with an edit open does nothing).
  stack_->OnAsked([this](bool redo) {
    // An undo result is the undo library's, not the toolkit's: dropped as is.
    std::ignore = redo ? Redo() : Undo();
    // An app's own `Undo` may not call this class's.
    StackAsked();
  });
}
Document::~Document() = default;

undo::UndoStack &Document::UndoStack() { return *stack_; }

bool Document::CanUndo() const { return stack_->CanUndo(); }

bool Document::CanRedo() const { return stack_->CanRedo(); }

std::expected<void, undo::Error> Document::Undo() {
  const auto done = stack_->Undo();
  StackAsked();
  return done;
}

std::expected<void, undo::Error> Document::Redo() {
  const auto done = stack_->Redo();
  StackAsked();
  return done;
}

// The step of a reload whose reversal could not read goes back (R15): not
// inside the reversal, where the stack refuses it.
void Document::StackAsked() {
  if (link_ && link_->asked) {
    link_->asked();
  }
}

void Document::Refused() {
  if (link_ && link_->refused) {
    link_->refused();
  }
}

void Document::Accepted() {
  if (link_ && link_->accepted) {
    link_->accepted();
  }
}

namespace {

constexpr const char *kFileMenu = "File";
constexpr const char *kEditMenu = "Edit";

// Adds an item that runs `handler` when picked, and gives it, or null when the
// toolkit refuses.
toolkit::MenuItem *AddItem(toolkit::Menu &menu, const char *title,
                           const char *shortcut,
                           std::function<void()> handler) {
  auto item = menu.AddItem(title, shortcut);
  if (!item) {
    return nullptr;
  }
  item->get().OnPicked(std::move(handler));
  return &item->get();
}

}  // namespace

DocumentController::Impl::~Impl() {
  // The watch on the watcher's descriptor goes before the watcher does.
  watch_.reset();
  // The documents outlive nothing of the controller's: what they call is
  // emptied first.
  for (auto &[doc, entry] : entries_) {
    if (entry.link) {
      *entry.link = detail::DocumentLink{};
    }
    // A document's stack goes before its window, which lets go of it as it
    // closes (`Window::OnClosed`): the window ends here, not as the window
    // of a document the user closed.
    entry.closing = true;
    if (entry.window != nullptr) {
      entry.window->Close();
    }
  }
  // A Save or Open window shown now answers into nothing, and its chooser
  // lives until it has: the answer is posted by `Close`, and so is the keeper.
  for (auto &[dialog, open] : choosers_open_) {
    open.link->Detach();
    open.chooser->Close();
    application_->Post([kept = std::make_shared<Chooser>(std::move(open))] {});
  }
  // The handlers the controller set are no more, as Files' own are not.
  application_->OnReopen({});
  application_->OnOpen({});
  application_->OnQuit({});
}

std::function<void()> DocumentController::Impl::Guarded(
    std::function<void()> action) const {
  return [life = std::weak_ptr<int>(life_), action = std::move(action)] {
    if (!life.expired()) {
      action();
    }
  };
}

std::expected<void, toolkit::Error> DocumentController::Impl::Start() {
  StartTracking();
  BuildMenus();
  application_->OnReopen(Guarded([this] { Apply(state_.Reopen()); }));
  application_->OnOpen(
      [this, life = std::weak_ptr<int>(life_)](const std::string &path) {
        if (!life.expired()) {
          Apply(detail::DocumentState::Open(path));
        }
      });
  application_->OnQuit([this, life = std::weak_ptr<int>(life_)] {
    if (life.expired()) {
      return true;
    }
    // Every document settles first, even when none is edited (R28): the quit
    // goes on, or is dropped, as the settles end.
    Apply(state_.Quit());
    return false;
  });
  failed_.reset();
  Apply(state_.Start(application_->StartedToOpen()));
  if (failed_) {
    return std::unexpected(*failed_);
  }
  return {};
}

void DocumentController::Impl::BuildMenus() {
  if (auto file = application_->AddMenu(kFileMenu)) {
    toolkit::Menu &menu = file->get();
    static_cast<void>(AddItem(menu, "New", "Super+N",
                              Guarded([this] { Apply(state_.New()); })));
    static_cast<void>(AddItem(menu, "Open\xE2\x80\xA6", "Super+O",
                              Guarded([this] { Apply(state_.OpenWindow()); })));
    AddRecentMenu(menu);
    Ignore(menu.AddSeparator());
    close_ = AddItem(menu, "Close Window", "", Guarded([this] {
                       if (const auto doc = state_.FocusedDocument()) {
                         Apply(state_.Close(*doc));
                       }
                     }));
    save_ = AddItem(menu, "Save", "Super+S", Guarded([this] {
                      if (const auto doc = state_.FocusedDocument()) {
                        Apply(state_.Save(*doc));
                      }
                    }));
    save_as_ =
        AddItem(menu, "Save As\xE2\x80\xA6", "Super+Shift+S", Guarded([this] {
                  if (const auto doc = state_.FocusedDocument()) {
                    Apply(state_.SaveAs(*doc));
                  }
                }));
  }
  if (options_.edit_menu) {
    if (auto edit = application_->AddMenu(kEditMenu)) {
      toolkit::Menu &menu = edit->get();
      Ignore(toolkit::AddUndoItems(*application_, menu));
    }
  }
  UpdateMenus();
}

void DocumentController::Impl::UpdateMenus() const {
  const detail::MenuState menu = state_.Menu();
  if (close_ != nullptr) {
    Ignore(close_->SetEnabled(menu.close));
  }
  if (save_ != nullptr) {
    Ignore(save_->SetEnabled(menu.save));
  }
  if (save_as_ != nullptr) {
    Ignore(save_as_->SetEnabled(menu.save_as));
  }
}

void DocumentController::Impl::Focused(detail::DocId doc) {
  state_.Focused(doc);
  UpdateMenus();
}

// The window ended and nothing here asked it to: the display refused or ended
// it.
void DocumentController::Impl::Gone(detail::DocId doc) {
  const auto found = entries_.find(doc);
  if (found == entries_.end() || found->second.closing) {
    return;
  }
  found->second.window = nullptr;
  Apply(state_.Gone(doc));
}

// Gives the document its link, and takes the window's close button, focus and
// ending.
void DocumentController::Impl::Bind(detail::DocId doc, Entry &entry) {
  auto link = std::make_shared<detail::DocumentLink>();
  // Edited follows the clean mark, and the Edit items the stack (R53).
  undo::UndoStack &stack = entry.document->UndoStack();
  stack.OnChanged(Guarded([this, doc, &stack] {
    Apply(state_.Edited(doc, !stack.IsClean()));
    UpdateMenus();
  }));
  // The document may be inside its own call: what it asks is done after.
  link->refused = Guarded([this, doc] {
    application_->Post(Guarded([this, doc] { WindowRefused(doc); }));
  });
  link->accepted = Guarded([this, doc] { WindowAccepted(doc); });
  link->asked = Guarded([this, doc] { AskedDone(doc); });
  entry.link = link;
  detail::DocumentBinder::Bind(*entry.document, std::move(link));
}

DocumentController::DocumentController(toolkit::Application &application,
                                       DocumentFiles &files,
                                       FileChoosers &choosers,
                                       MakeDocument make,
                                       DocumentOptions options)
    : impl_(std::make_unique<Impl>(application, files, choosers,
                                   std::move(make), std::move(options), nullptr,
                                   nullptr)) {}

DocumentController::DocumentController(
    toolkit::Application &application, DocumentFiles &files,
    FileChoosers &choosers, MakeDocument make, DocumentOptions options,
    fileoperations::FileWatcher &watcher, RecentStore &recent)
    : impl_(std::make_unique<Impl>(application, files, choosers,
                                   std::move(make), std::move(options),
                                   &watcher, &recent)) {}

DocumentController::~DocumentController() = default;

std::expected<void, toolkit::Error> DocumentController::Start() {
  return impl_->Start();
}

// jscpd:ignore-start (a definition repeats its declaration)
std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
ShowDocumentWindow(
    toolkit::Application &application, const std::string &title,
    toolkit::Size size, toolkit::Size minimum,
    const std::function<std::expected<void, toolkit::Error>(toolkit::Window &)>
        &build) {
  // jscpd:ignore-end
  auto made = application.CreateWindow(title, size, {.minimum = minimum});
  if (!made) {
    return std::unexpected(made.error());
  }
  toolkit::Window &window = made->get();
  if (const auto built = build(window); !built) {
    window.Close();
    return std::unexpected(built.error());
  }
  return std::ref(window);
}

}  // namespace solibre::appframework
