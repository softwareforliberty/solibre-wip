#include <solibre/toolkit/document.h>

// jscpd:ignore-start (each file names the headers it uses)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
// jscpd:ignore-end

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/file_chooser.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/undo_stack.h>
#include <solibre/toolkit/window.h>

#include "core/document_state.h"
#include "document_impl.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit {

Document::Document(Application &application, MemoryPort &memory)
    : stack_(std::make_unique<class UndoStack>(application, memory)) {}
Document::~Document() = default;

UndoStack &Document::UndoStack() { return *stack_; }

bool Document::CanUndo() const { return stack_->CanUndo(); }

bool Document::CanRedo() const { return stack_->CanRedo(); }

std::expected<void, Error> Document::Undo() { return stack_->Undo(); }

std::expected<void, Error> Document::Redo() { return stack_->Redo(); }

void Document::Refused() {
  if (link_ && link_->refused) {
    link_->refused();
  }
}

namespace {

constexpr const char *kFileMenu = "File";
constexpr const char *kEditMenu = "Edit";

// What a toolkit call gave, dropped: a menu item that can't be updated is
// left as it was.
template <typename T>
void Ignore(const std::expected<T, Error> & /*result*/) {}

// Adds an item that runs `handler` when picked, and gives it, or null when the
// toolkit refuses.
MenuItem *AddItem(Menu &menu, const char *title, const char *shortcut,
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
  // The documents outlive nothing of the controller's: what they call is
  // emptied first.
  for (auto &[doc, entry] : entries_) {
    if (entry.link) {
      *entry.link = detail::DocumentLink{};
    }
  }
}

std::function<void()> DocumentController::Impl::Guarded(
    std::function<void()> action) const {
  return [life = std::weak_ptr<int>(life_), action = std::move(action)] {
    if (!life.expired()) {
      action();
    }
  };
}

bool DocumentController::Impl::Start() {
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
  failed_ = false;
  Apply(state_.Start(application_->StartedToOpen()));
  return !failed_;
}

void DocumentController::Impl::BuildMenus() {
  if (auto file = application_->AddMenu(kFileMenu)) {
    Menu &menu = file->get();
    static_cast<void>(AddItem(menu, "New", "Super+N",
                              Guarded([this] { Apply(state_.New()); })));
    static_cast<void>(AddItem(menu, "Open\xE2\x80\xA6", "Super+O",
                              Guarded([this] { Apply(state_.OpenWindow()); })));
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
      Menu &menu = edit->get();
      undo_ = AddItem(menu, "Undo", "Super+Z", Guarded([this] {
                        if (Document *document = FocusedDocument()) {
                          Ignore(document->Undo());
                        }
                      }));
      redo_ = AddItem(menu, "Redo", "Super+Shift+Z", Guarded([this] {
                        if (Document *document = FocusedDocument()) {
                          Ignore(document->Redo());
                        }
                      }));
    }
  }
  UpdateMenus();
}

void DocumentController::Impl::UpdateMenus() {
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
  const Document *focused = FocusedDocument();
  if (undo_ != nullptr) {
    Ignore(undo_->SetEnabled(focused != nullptr && focused->CanUndo()));
  }
  if (redo_ != nullptr) {
    Ignore(redo_->SetEnabled(focused != nullptr && focused->CanRedo()));
  }
}

Document *DocumentController::Impl::FocusedDocument() {
  const auto doc = state_.FocusedDocument();
  if (!doc) {
    return nullptr;
  }
  const auto found = entries_.find(*doc);
  return found == entries_.end() ? nullptr : found->second.document.get();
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
  UndoStack &stack = entry.document->UndoStack();
  stack.OnChanged(Guarded([this, doc, &stack] {
    Apply(state_.Edited(doc, !stack.IsClean()));
    UpdateMenus();
  }));
  // The document may be inside its own call: what it asks is done after.
  link->refused = Guarded([this, doc] {
    application_->Post(
        Guarded([this, doc] { Apply(state_.ContentRefused(doc)); }));
  });
  entry.link = link;
  detail::DocumentBinder::Bind(*entry.document, std::move(link));
}

DocumentController::DocumentController(Application &application,
                                       DocumentFiles &files,
                                       FileChoosers &choosers,
                                       MakeDocument make,
                                       DocumentOptions options)
    : impl_(std::make_unique<Impl>(application, files, choosers,
                                   std::move(make), std::move(options))) {}

DocumentController::~DocumentController() = default;

bool DocumentController::Start() { return impl_->Start(); }

}  // namespace solibre::toolkit
// jscpd:ignore-end
